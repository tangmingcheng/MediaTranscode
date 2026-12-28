#include "DrmScanoutLease.h"
#include "DrmPortLease.h"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <map>
#include <vector>
#include <unistd.h>
#include <xf86drm.h>

namespace media::display {
using Wait = ffmpeg::graph::MediaPresentationWait;
struct DrmScanoutLease::Master {
    explicit Master(const std::string& card)
        : path(card), fd(::open(path.c_str(), O_RDWR | O_CLOEXEC)) {}
    Master(const Master&) = delete;
    Master& operator=(const Master&) = delete;
    ~Master() { if (fd >= 0) ::close(fd); }

    const std::string path;
    const int fd;
    std::mutex imports;
    std::vector<DrmPlanePlacement> reservations;
};

struct DrmScanoutLease::Registry {
    std::mutex mutex;
    std::map<std::string, std::unique_ptr<Master>> cards;
};

Result<std::unique_ptr<DrmScanoutLease>, DrmScanoutFailure> DrmScanoutLease::acquire(
    DrmPortLease& port, int width, int height, unsigned format)
{
    using Lease = Result<std::unique_ptr<DrmScanoutLease>, DrmScanoutFailure>;
    auto found = port.snapshot();
    if (!found) return Lease::failure({found.error(), Wait::None});
    if (found.value().connection == DRM_MODE_DISCONNECTED) return Lease::success(nullptr);
    const auto& path = found.value().card;
    static const auto registry = std::make_shared<Registry>();
    std::lock_guard lock(registry->mutex);
    auto existing = registry->cards.find(path);
    std::unique_ptr<Master> opened;
    if (existing == registry->cards.end()) {
        std::lock_guard access(drmPrimaryAccess());
        opened = std::make_unique<Master>(path);
        if (opened->fd < 0) return Lease::failure({ErrorInfo::ioFailure("open KMS card", errno), Wait::None});
        // Authentication alone does not establish ownership on vendor kernels.
        if (drmSetMaster(opened->fd) != 0) {
            const int error = errno;
            return Lease::failure({ErrorInfo::ioFailure("dedicated HDMI requires DRM master", error),
                error == EBUSY ? Wait::DisplayOwner : Wait::None});
        }
        if (drmSetClientCap(opened->fd, DRM_CLIENT_CAP_ASPECT_RATIO, 1) != 0)
            return Lease::failure({ErrorInfo::ioFailure("enable DRM mode aspect metadata", errno), Wait::None});
        if (drmSetClientCap(opened->fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0)
            return Lease::failure({ErrorInfo::ioFailure("enable DRM atomic modesetting", errno), Wait::None});
    }
    auto& master = opened ? *opened : *existing->second;
    if (auto refreshed = port.probeModes(master.fd, found.value().connectorId); !refreshed)
        return Lease::failure({refreshed.error(), Wait::None});
    auto snapshot = port.snapshot();
    if (!snapshot) return Lease::failure({snapshot.error(), Wait::None});
    if (snapshot.value().card != path || snapshot.value().connectorId != found.value().connectorId)
        return Lease::failure({ErrorInfo::hardwareUnavailable("KMS card changed during reservation"), Wait::None});
    if (snapshot.value().connection == DRM_MODE_DISCONNECTED) return Lease::success(nullptr);
    auto placement = DrmScanoutPlanner::plan(master.fd, snapshot.value(), width, height, format, master.reservations);
    if (!placement) return Lease::failure(placement.error());

    auto lease = std::unique_ptr<DrmScanoutLease>(new DrmScanoutLease(registry, placement.value()));
    master.reservations.push_back(placement.value());
    if (opened) registry->cards.emplace(path, std::move(opened));
    lease->m_master = &master;
    return Lease::success(std::move(lease));
}

int DrmScanoutLease::fd() const noexcept { return m_master->fd; }
std::mutex& DrmScanoutLease::imports() const noexcept { return m_master->imports; }

DrmScanoutLease::~DrmScanoutLease()
{
    if (!m_master) return;
    std::lock_guard lock(m_registry->mutex);
    std::erase_if(m_master->reservations, [&](const auto& route) { return route.plane == m_placement.plane; });
    if (m_master->reservations.empty()) m_registry->cards.erase(m_registry->cards.find(m_master->path));
}
} // namespace media::display
