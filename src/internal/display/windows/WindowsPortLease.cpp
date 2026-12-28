#include "internal/display/windows/WindowsPortLease.h"

#include <windows.h>
#include <array>
#include <utility>

extern "C" {
#include <libavutil/mem.h>
#include <libavutil/sha.h>
}

namespace media::display {

Result<std::unique_ptr<WindowsPortLease>> WindowsPortLease::acquire(const std::string& port)
{
    using Lease = Result<std::unique_ptr<WindowsPortLease>>;
    if (port.empty()) return Lease::failure(ErrorInfo::invalidArgument("Missing HDMI port identity"));
    // Escaped adapter paths can exceed MAX_PATH. Use the entire canonical port ID.
    std::unique_ptr<AVSHA, decltype(&av_free)> hash(av_sha_alloc(), av_free);
    if (!hash) return Lease::failure(ErrorInfo::allocationFailed("HDMI port identity digest"));
    if (av_sha_init(hash.get(), 256) < 0)
        return Lease::failure(ErrorInfo::unsupported("HDMI port identity requires SHA-256"));
    av_sha_update(hash.get(), reinterpret_cast<const uint8_t*>(port.data()), port.size());
    std::array<uint8_t, 32> digest{};
    av_sha_final(hash.get(), digest.data());
    std::wstring name = L"Global\\MediaTranscode.HDMI.";
    constexpr wchar_t hex[] = L"0123456789ABCDEF";
    for (auto byte : digest) {
        name += hex[byte >> 4];
        name += hex[byte & 15];
    }
    auto lease = std::unique_ptr<WindowsPortLease>(new WindowsPortLease(port));
    // Only existence matters. The graph can release ownership on another thread.
    SetLastError(ERROR_SUCCESS);
    lease->m_handle = CreateEventW(nullptr, TRUE, FALSE, name.c_str());
    const auto error = GetLastError();
    if (lease->m_handle && error == ERROR_ALREADY_EXISTS)
        return Lease::failure(ErrorInfo::wouldBlock("HDMI port already reserved"));
    if (!lease->m_handle)
        return Lease::failure(ErrorInfo::ioFailure("CreateEventW HDMI port lease", error));
    return Lease::success(std::move(lease));
}

Result<std::optional<WindowsConnectorSnapshot>> WindowsPortLease::snapshot() const
{
    using Snapshot = Result<std::optional<WindowsConnectorSnapshot>>;
    auto inventory = inspectHdmiConnectors();
    // Enumeration already excludes ambiguous connector identities.
    for (auto& connector : inventory.connectors)
        if (connector.port == m_port) return Snapshot::success(std::move(connector));
    if (!inventory.errors.empty())
        return Snapshot::failure(ErrorInfo::hardwareUnavailable(inventory.errors.front()));
    // A complete topology can temporarily omit a previously bound output.
    return Snapshot::success(std::nullopt);
}

WindowsPortLease::~WindowsPortLease()
{
    if (m_handle) CloseHandle(m_handle);
}

} // namespace media::display
