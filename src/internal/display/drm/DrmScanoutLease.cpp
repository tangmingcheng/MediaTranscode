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

namespace {
Result<DrmPlanePlacement, DrmScanoutFailure> planPlacement(const DrmConnectorSnapshot& port, int width, int height,
    unsigned format, const std::vector<DrmPlanePlacement>& reserved)
{
    using Route = Result<DrmPlanePlacement, DrmScanoutFailure>;
    if (port.connection != DRM_MODE_CONNECTED)
        return Route::failure({ErrorInfo::hardwareUnavailable("unknown HDMI connection state"), Wait::None});
    if (!port.active || !port.activeCrtcId)
        return Route::failure({ErrorInfo::hardwareUnavailable("no active mode on the reserved HDMI connector"),
            Wait::Inactive});
    if (std::any_of(reserved.begin(), reserved.end(), [&](const auto& route) {
            return route.crtc == port.activeCrtcId;
        }))
        return Route::failure({ErrorInfo::wouldBlock("HDMI scanout already reserved on this CRTC"), Wait::Controller});
    const auto& mode = *port.active;
    if (int64_t(width) * mode.vdisplay != int64_t(height) * mode.hdisplay)
        return Route::failure({ErrorInfo::unsupported("presentation needs a planned aspect conversion"), Wait::None});
    // Do not replace a bound plane. It may be the console framebuffer.
    std::optional<std::uint64_t> occupiedTop;
    for (const auto& route : port.routes) {
        if (route.crtcId != port.activeCrtcId || route.boundCrtcId != port.activeCrtcId) continue;
        if (!route.zPosition)
            return Route::failure({ErrorInfo::unsupported("active KMS plane has unknown stacking order"), Wait::None});
        if (!occupiedTop || *route.zPosition > *occupiedTop) occupiedTop = route.zPosition;
    }
    const auto candidate = std::find_if(port.routes.begin(), port.routes.end(), [&](const auto& route) {
        return route.crtcId == port.activeCrtcId && !route.boundCrtcId &&
            (!occupiedTop || (route.zPosition && *route.zPosition > *occupiedTop)) &&
            std::find(route.formats.begin(), route.formats.end(), format) != route.formats.end() &&
            std::none_of(reserved.begin(), reserved.end(), [&](const auto& other) {
                return other.plane == route.planeId;
            });
    });
    if (candidate == port.routes.end())
        return Route::failure({ErrorInfo::hardwareUnavailable("no visible unbound plane for the planned KMS format"), Wait::Plane});
    return Route::success({candidate->crtcId, candidate->planeId, static_cast<unsigned>(width),
        static_cast<unsigned>(height), 0, 0, mode.hdisplay, mode.vdisplay});
}
} // namespace

Result<std::unique_ptr<DrmScanoutLease>, DrmScanoutFailure> DrmScanoutLease::acquire(
    const DrmPortLease& port, int width, int height, unsigned format)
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
        if (drmSetClientCap(opened->fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0)
            return Lease::failure({ErrorInfo::ioFailure("enable DRM atomic modesetting", errno), Wait::None});
    }
    auto& master = opened ? *opened : *existing->second;
    auto snapshot = port.snapshot();
    if (!snapshot) return Lease::failure({snapshot.error(), Wait::None});
    if (snapshot.value().card != path)
        return Lease::failure({ErrorInfo::hardwareUnavailable("KMS card changed during reservation"), Wait::None});
    if (snapshot.value().connection == DRM_MODE_DISCONNECTED) return Lease::success(nullptr);
    auto placement = planPlacement(snapshot.value(), width, height, format, master.reservations);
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
