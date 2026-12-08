#include "internal/graph/planner/realtime/MediaRealtimeDeploymentEnvelope.h"

#include "internal/graph/model/MediaNumericIpAddress.h"

#include <limits>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

constexpr std::uint64_t Ipv4HeaderBytes = 20;
constexpr std::uint64_t Ipv6HeaderBytes = 40;
constexpr std::uint64_t UdpHeaderBytes = 8;
constexpr std::uint64_t MaximumUdpLength = 65'535;
constexpr std::uint64_t MaximumIpv4PacketBytes = 65'535;
constexpr std::uint64_t MaximumIpv6PacketBytesWithoutJumbogram =
    MaximumUdpLength + Ipv6HeaderBytes;

bool positive(MediaRunningTime value) noexcept
{
    return value > MediaRunningTime::fromNanoseconds(0);
}

} // namespace

MediaRealtimeDeploymentEnvelope::MediaRealtimeDeploymentEnvelope(
    MediaRealtimeDeploymentEnvelopeEncoding encoding) noexcept
    : m_encoding(std::move(encoding))
{
}

::media::Result<MediaRealtimeDeploymentEnvelope>
MediaRealtimeDeploymentEnvelope::decode(
    MediaRealtimeDeploymentEnvelopeEncoding encoding)
{
    const auto& scope = encoding.serviceScope;
    const auto& mtu = encoding.mtu;
    const auto& service = encoding.service;
    const auto& resources = encoding.resources;
    const auto& latency = encoding.latency;
    const auto& observation = encoding.observation;
    const auto& localPorts = encoding.localPorts;
    const auto ipHeaderBytes = mtu.addressFamily == MediaIpAddressFamily::Ipv4
        ? Ipv4HeaderBytes
        : mtu.addressFamily == MediaIpAddressFamily::Ipv6
            ? Ipv6HeaderBytes
            : 0;
    const bool validScope =
        (scope.kind == MediaDatagramServiceScopeKind::ManagedEgress ||
         scope.kind == MediaDatagramServiceScopeKind::ProvisionedEgress) &&
        !scope.scopeId.empty() && !scope.coverageAuthority.empty();
    const bool validMtu = !mtu.authority.empty() && ipHeaderBytes > 0 &&
        mtu.remotePort != 0 && MediaNumericIpAddress::create(mtu.addressFamily, mtu.remoteNumericAddress) &&
        mtu.maximumIpPacketBytes <=
            (mtu.addressFamily == MediaIpAddressFamily::Ipv4
                 ? MaximumIpv4PacketBytes
                 : MaximumIpv6PacketBytesWithoutJumbogram) &&
        mtu.maximumIpPacketBytes > ipHeaderBytes + UdpHeaderBytes &&
        mtu.senderMaximumPayloadBytes > 0 &&
        mtu.senderMaximumPayloadBytes <= MaximumUdpLength - UdpHeaderBytes &&
        mtu.senderMaximumPayloadBytes <=
            mtu.maximumIpPacketBytes - ipHeaderBytes - UdpHeaderBytes;
    const bool validService = !service.authority.empty() &&
        service.provisionedCapacityWireBytesPerSecond > 0;
    const auto topology = mediaDatagramProtocolTopology(resources.protocolLayout);
    const bool validResources = topology && !resources.authority.empty() &&
        resources.maximumNetworkMemoryBytes > 0;
    auto mpegTsFacts = validateMpegTsProducerPlan(resources.protocolLayout, resources.mpegTsProducer);
    if (!mpegTsFacts) return ::media::Result<MediaRealtimeDeploymentEnvelope>::failure(mpegTsFacts.error());
    if (resources.mpegTsProducer && resources.mpegTsProducer->maximumDatagramBytes > mtu.senderMaximumPayloadBytes)
        return ::media::Result<MediaRealtimeDeploymentEnvelope>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS producer exceeds deployment MTU"));
    auto producerFacts = validateRawRtpProducerPlans(resources.protocolLayout, resources.rawRtpProducers);
    if (!producerFacts) return ::media::Result<MediaRealtimeDeploymentEnvelope>::failure(producerFacts.error());
    for (const auto& producer : resources.rawRtpProducers) {
        if (producer.emission.maximumDatagramBytes() != mtu.senderMaximumPayloadBytes)
            return ::media::Result<MediaRealtimeDeploymentEnvelope>::failure(
                ::media::ErrorInfo::invalidArgument("Raw RTP producer MTU differs from deployment"));
    }
    const auto localAddress = MediaNumericIpAddress::create(
        localPorts.addressFamily, localPorts.numericAddress);
    const bool validLocalPorts = localAddress &&
        localPorts.addressFamily == mtu.addressFamily &&
        topology && localPorts.portCount >= topology.value().endpointRoles.size() &&
        !localPorts.authority.empty() &&
        (localPorts.firstPort == 0 ||
         static_cast<std::uint32_t>(localPorts.firstPort) +
                static_cast<std::uint32_t>(localPorts.portCount) - 1U <=
            static_cast<std::uint32_t>(
                (std::numeric_limits<std::uint16_t>::max)()));
    const bool validLatency = (latency.residenceOrigin == MediaWireResidenceOrigin::PreparedTrafficEstimate ||
        latency.residenceOrigin == MediaWireResidenceOrigin::DeploymentLimit) && !latency.authority.empty() &&
        positive(latency.targetResidence) &&
        latency.maximumResidence >= latency.targetResidence &&
        positive(latency.maximumReleaseJitter) &&
        latency.maximumReleaseJitter < latency.maximumResidence &&
        !latency.releaseJitterAuthority.empty();
    const bool validObservation = !observation.authority.empty() &&
        observation.maximumRunDatagrams > 0 &&
        positive(observation.maximumDrainResidence) &&
        observation.maximumDrainResidence <= latency.maximumResidence &&
        observation.evidencePolicy !=
            MediaRealtimeTransmitEvidencePolicy::Unknown;
    const bool validTransportTiming =
        !encoding.transportTiming.authority.empty() &&
        positive(encoding.transportTiming.senderTransportLead) &&
        encoding.transportTiming.encodedReservationLead >= encoding.transportTiming.senderTransportLead &&
        (latency.residenceOrigin != MediaWireResidenceOrigin::DeploymentLimit ||
         encoding.transportTiming.encodedReservationLead == latency.maximumResidence) &&
        encoding.transportTiming.senderTransportLead >=
            encoding.latency.maximumResidence;
    const bool validRtcpSession = !encoding.rtcpSession ||
        (encoding.rtcpSession->maximumSessionMembers >= 2 &&
         !encoding.rtcpSession->authority.empty());
    if (!validScope || !validMtu || !validService || !validResources ||
        !validLocalPorts ||
        !validLatency || !validObservation || !validTransportTiming ||
        !validRtcpSession) {
        return ::media::Result<MediaRealtimeDeploymentEnvelope>::failure(
            ::media::ErrorInfo::invalidArgument(
                "realtime deployment envelope requires authoritative service scope, MTU, provisioned service capacity, resource, latency, and observation facts"));
    }
    return ::media::Result<MediaRealtimeDeploymentEnvelope>::success(
        MediaRealtimeDeploymentEnvelope(std::move(encoding)));
}

} // namespace media::ffmpeg::graph
