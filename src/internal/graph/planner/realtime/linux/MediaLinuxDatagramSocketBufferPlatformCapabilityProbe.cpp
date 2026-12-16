#include "internal/graph/planner/realtime/MediaDatagramSocketBufferPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeDeploymentEnvelope.h"
#include "internal/graph/planner/realtime/linux/MediaLinuxSocketProbeHandle.h"

#ifdef __linux__

#include <arpa/inet.h>
#include <linux/sockios.h>
#include <sys/ioctl.h>
#include <memory>
#include <new>
#include <cerrno>
#include <cstdint>
#include <limits>
#include <netinet/in.h>
#include <sys/socket.h>

#include <string>

namespace media::ffmpeg::graph {
namespace {

::media::Result<std::uint64_t> effectiveSendBuffer(
    int socketHandle,
    int apiRequestedBytes) noexcept
{
    using Result = ::media::Result<std::uint64_t>;
    if (::setsockopt(socketHandle, SOL_SOCKET, SO_SNDBUF,
                     &apiRequestedBytes, sizeof(apiRequestedBytes)) != 0) {
        return Result::failure(::media::ErrorInfo::ioFailure(
            "Linux SO_SNDBUF capability probe set failed", errno));
    }
    int effectiveBytes = 0;
    socklen_t size = sizeof(effectiveBytes);
    if (::getsockopt(socketHandle, SOL_SOCKET, SO_SNDBUF,
                     &effectiveBytes, &size) != 0 ||
        size != sizeof(effectiveBytes) || effectiveBytes <= 0) {
        return Result::failure(::media::ErrorInfo::ioFailure(
            "Linux SO_SNDBUF capability probe read failed", errno));
    }
    return Result::success(static_cast<std::uint64_t>(effectiveBytes));
}

} // namespace

::media::Result<MediaDatagramSocketBufferPlatformCapability>
MediaDatagramSocketBufferPlatformCapabilityProbe::scan(
    std::uint64_t minimumRequiredEffectiveBytes,
    const MediaRealtimeDeploymentMtuFact& route,
        std::uint64_t maximumPayloadBytes,
        std::uint64_t socketDatagrams) noexcept
{
    using Result =
        ::media::Result<MediaDatagramSocketBufferPlatformCapability>;
    if (minimumRequiredEffectiveBytes == 0) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Linux SO_SNDBUF probe target must be positive"));
    }
    int nativeFamily = AF_UNSPEC;
    switch (route.addressFamily) {
    case MediaIpAddressFamily::Ipv4:
        nativeFamily = AF_INET;
        break;
    case MediaIpAddressFamily::Ipv6:
        nativeFamily = AF_INET6;
        break;
    }
    if (nativeFamily == AF_UNSPEC) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Linux SO_SNDBUF probe address family is unsupported"));
    }
    MediaLinuxSocketProbeHandle socketHandle(
        ::socket(nativeFamily, SOCK_DGRAM | SOCK_CLOEXEC, IPPROTO_UDP));
    if (socketHandle.get() < 0) {
        return Result::failure(::media::ErrorInfo::ioFailure(
            "Linux SO_SNDBUF capability probe socket failed", errno));
    }
    auto minimum = effectiveSendBuffer(socketHandle.get(), 1);
    constexpr int MaximumKernelRequest =
        (std::numeric_limits<int>::max)() / 2;
    auto maximum =
        effectiveSendBuffer(socketHandle.get(), MaximumKernelRequest);
    if (!minimum || !maximum) {
        return Result::failure(
            !minimum ? minimum.error() : maximum.error());
    }
    if (maximum.value() < minimum.value() ||
        maximum.value() % 2U != 0) {
        return Result::failure(::media::ErrorInfo::unsupported(
            "Linux SO_SNDBUF capability probe returned inconsistent bounds"));
    }
    if (route.remotePort == 0 || maximumPayloadBytes == 0 ||
        maximumPayloadBytes > route.senderMaximumPayloadBytes || socketDatagrams == 0) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Linux UDP charge probe requires a destination and planned datagram geometry"));
    }
    sockaddr_storage destination{};
    void* address = nullptr;
    socklen_t length = 0;
    if (nativeFamily == AF_INET) {
        auto& ipv4 = reinterpret_cast<sockaddr_in&>(destination);
        ipv4.sin_family = AF_INET;
        ipv4.sin_port = htons(route.remotePort);
        address = &ipv4.sin_addr;
        length = sizeof(ipv4);
    } else {
        auto& ipv6 = reinterpret_cast<sockaddr_in6&>(destination);
        ipv6.sin6_family = AF_INET6;
        ipv6.sin6_port = htons(route.remotePort);
        address = &ipv6.sin6_addr;
        length = sizeof(ipv6);
    }
    if (::inet_pton(nativeFamily, route.remoteNumericAddress.c_str(), address) != 1) {
        return Result::failure(::media::ErrorInfo::invalidArgument("Invalid UDP charge probe destination"));
    }
    auto payload = std::unique_ptr<char[]>(new (std::nothrow) char[maximumPayloadBytes]{});
    if (!payload) return Result::failure(::media::ErrorInfo::allocationFailed("Linux UDP charge probe"));
    // Keep a single datagram corked on this private socket. Close discards it.
    const auto sent = ::sendto(socketHandle.get(), payload.get(), maximumPayloadBytes,
        MSG_MORE | MSG_DONTWAIT, reinterpret_cast<const sockaddr*>(&destination), length);
    if (sent < 0) return Result::failure(::media::ErrorInfo::ioFailure(
        "Linux UDP corked allocation probe failed", errno));
    int charge = 0;
    if (::ioctl(socketHandle.get(), SIOCOUTQ, &charge) < 0) {
        return Result::failure(::media::ErrorInfo::ioFailure("Linux UDP SIOCOUTQ charge probe failed", errno));
    }
    if (static_cast<std::uint64_t>(sent) != maximumPayloadBytes || charge <= 0 ||
        static_cast<std::uint64_t>(charge) < maximumPayloadBytes) {
        return Result::failure(::media::ErrorInfo::unsupported("Linux UDP allocation charge could not be established"));
    }
    if (socketDatagrams > maximum.value() / static_cast<std::uint64_t>(charge)) {
        return Result::failure(::media::ErrorInfo::unsupported("Linux UDP residence and burst allocation exceeds SO_SNDBUF capability"));
    }
    return Result::success(MediaDatagramSocketBufferPlatformCapability{
        MediaDatagramSocketBufferAccounting::LinuxDoubled,
        minimum.value(),
        maximum.value(),
        maximum.value() / 2U,
        "Linux socket(7) doubled SO_SNDBUF with kernel min/wmem_max and route MSG_MORE/SIOCOUTQ charge probe",
        socketDatagrams * static_cast<std::uint64_t>(charge),
        static_cast<std::uint64_t>(charge)});
}

} // namespace media::ffmpeg::graph

#endif
