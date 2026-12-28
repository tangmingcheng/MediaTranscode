#include "DrmPortLease.h"

#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace media::display {
namespace {
using Snapshot = Result<DrmConnectorSnapshot>;

Snapshot lookup(std::string_view portId)
{
    auto inventory = inspectHdmiConnectors();
    DrmConnectorSnapshot* match = nullptr;
    for (auto& port : inventory.connectors) {
        if (port.port != portId) continue;
        if (match) return Snapshot::failure(ErrorInfo::invalidArgument("ambiguous HDMI port_id"));
        match = &port;
    }
    if (!match) {
        if (!inventory.errors.empty())
            return Snapshot::failure(ErrorInfo::hardwareUnavailable(inventory.errors.front()));
        return Snapshot::failure(ErrorInfo::invalidArgument("unknown HDMI port_id"));
    }
    // Do not mistake failed KMS property or encoder reads for a resource wait.
    for (const auto& error : inventory.errors) {
        if (error.starts_with(match->card + " "))
            return Snapshot::failure(ErrorInfo::hardwareUnavailable(error));
    }
    return Snapshot::success(std::move(*match));
}

// Only enumerated names enter the path, never the supplied port_id.
std::filesystem::path connectorDirectory(const DrmConnectorSnapshot& port)
{
    return std::filesystem::path("/sys/class/drm") /
        (std::filesystem::path(port.card).filename().string() + "-" +
         std::filesystem::path(port.port).filename().string());
}
} // namespace

Result<std::unique_ptr<DrmPortLease>> DrmPortLease::acquire(std::string_view portId)
{
    using Lease = Result<std::unique_ptr<DrmPortLease>>;
    auto found = lookup(portId);
    if (!found) return Lease::failure(found.error());
    auto lease = std::unique_ptr<DrmPortLease>(new DrmPortLease(found.value().port));
    lease->m_directory = ::open(connectorDirectory(found.value()).c_str(),
        O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (lease->m_directory < 0)
        return Lease::failure(ErrorInfo::ioFailure("open DRM connector directory", errno));
    if (::flock(lease->m_directory, LOCK_EX | LOCK_NB) != 0) {
        const int error = errno;
        if (error == EWOULDBLOCK)
            return Lease::failure(ErrorInfo::wouldBlock("HDMI port already reserved"));
        return Lease::failure(ErrorInfo::ioFailure("flock DRM connector directory", error));
    }
    auto verified = lease->snapshot();
    if (!verified) return Lease::failure(verified.error());
    return Lease::success(std::move(lease));
}

Snapshot DrmPortLease::snapshot() const
{
    auto current = lookup(m_port);
    if (!current) return current;
    struct stat held{}, now{};
    if (::fstat(m_directory, &held) != 0 ||
        ::stat(connectorDirectory(current.value()).c_str(), &now) != 0)
        return Snapshot::failure(ErrorInfo::ioFailure("stat DRM connector directory", errno));
    if (held.st_dev != now.st_dev || held.st_ino != now.st_ino)
        return Snapshot::failure(ErrorInfo::hardwareUnavailable("DRM connector identity changed"));
    return current;
}

DrmPortLease::~DrmPortLease()
{
    if (m_directory >= 0) ::close(m_directory);
}
} // namespace media::display
