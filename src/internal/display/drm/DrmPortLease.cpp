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
    if (auto state = lease->connection(); !state) return Lease::failure(state.error());
    return Lease::success(std::move(lease));
}

Result<drmModeConnection> DrmPortLease::connection()
{
    using State = Result<drmModeConnection>;
    // Read the kernel's cached connector status through the locked directory.
    // A replacement directory with the same name must not inherit this lease.
    struct StatusFile {
        int fd;
        ~StatusFile() { if (fd >= 0) ::close(fd); }
    } file{::openat(m_directory, "status", O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
    if (file.fd < 0) return State::failure(ErrorInfo::ioFailure("open HDMI connector status", errno));
    char buffer[sizeof("disconnected\n")];
    ssize_t length;
    do {
        length = ::read(file.fd, buffer, sizeof(buffer));
    } while (length < 0 && errno == EINTR);
    if (length < 0) return State::failure(ErrorInfo::ioFailure("read HDMI connector status", errno));
    const std::string_view status(buffer, static_cast<std::size_t>(length));
    if (status == "connected\n") return State::success(DRM_MODE_CONNECTED);
    if (status == "disconnected\n") {
        m_probePending = true;
        return State::success(DRM_MODE_DISCONNECTED);
    }
    if (status == "unknown\n") return State::success(DRM_MODE_UNKNOWNCONNECTION);
    return State::failure(ErrorInfo::hardwareUnavailable("invalid HDMI connector status"));
}

Snapshot DrmPortLease::snapshot()
{
    auto current = lookup(m_port);
    if (!current) return current;
    struct stat held{}, now{};
    if (::fstat(m_directory, &held) != 0 ||
        ::stat(connectorDirectory(current.value()).c_str(), &now) != 0)
        return Snapshot::failure(ErrorInfo::ioFailure("stat DRM connector directory", errno));
    if (held.st_dev != now.st_dev || held.st_ino != now.st_ino)
        return Snapshot::failure(ErrorInfo::hardwareUnavailable("DRM connector identity changed"));
    if (current.value().connection == DRM_MODE_DISCONNECTED) m_probePending = true;
    return current;
}

Status DrmPortLease::probeModes(int masterFd, unsigned connector)
{
    // GETCONNECTOR with a forced probe is expensive. Refresh the kernel mode
    // list once per connection, then use current snapshots for resource retries.
    if (!m_probePending) return Status::success();
    std::unique_ptr<drmModeConnector, decltype(&drmModeFreeConnector)> current(
        drmModeGetConnector(masterFd, connector), drmModeFreeConnector);
    if (!current) return Status::failure(ErrorInfo::ioFailure("drmModeGetConnector", errno));
    m_probePending = current->connection != DRM_MODE_CONNECTED;
    return Status::success();
}

DrmPortLease::~DrmPortLease()
{
    if (m_directory >= 0) ::close(m_directory);
}
} // namespace media::display
