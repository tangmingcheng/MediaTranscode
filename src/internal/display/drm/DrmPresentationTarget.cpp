#include "DrmPresentationTarget.h"
#include "DrmFramePresenter.h"
#include "DrmPortLease.h"

#include <algorithm>
#include <cerrno>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <unistd.h>
#include <xf86drm.h>

namespace media::display {
namespace {
using Target = ffmpeg::graph::VideoPresentationTarget;
using Planned = Result<std::unique_ptr<Target>>;

struct Master {
    explicit Master(const std::string& path) : fd(::open(path.c_str(), O_RDWR | O_CLOEXEC)) {}
    Master(const Master&) = delete;
    Master& operator=(const Master&) = delete;
    ~Master() { if (fd >= 0) ::close(fd); }
    const int fd;
};

class DrmTarget final : public Target {
public:
    DrmTarget(std::unique_ptr<DrmPortLease> lease, std::unique_ptr<Master> master,
              DrmPlanePlacement placement, unsigned format)
        : m_lease(std::move(lease)), m_master(std::move(master)),
          m_presenter(m_master->fd, placement, format) {}

    Status submit(const ffmpeg::graph::MediaBufferRef& frame) override
    {
        if (!m_ready) {
            if (auto prepared = m_presenter.prepare(frame); !prepared) return prepared;
            m_ready = true;
        }
        return m_presenter.present(frame);
    }
    Status clear() override
    {
        m_ready = false;
        return m_presenter.stop();
    }
private:
    std::unique_ptr<DrmPortLease> m_lease;
    std::unique_ptr<Master> m_master;
    DrmFramePresenter m_presenter;
    bool m_ready = false;
};
} // namespace

Planned planDrmPresentation(const std::string& portId, int width, int height, AVPixelFormat format)
{
    if (format != AV_PIX_FMT_NV12 || width <= 0 || height <= 0)
        return Planned::failure(ErrorInfo::unsupported("unverified DRM presentation source layout"));
    auto lease = DrmPortLease::acquire(portId);
    if (!lease) return Planned::failure(lease.error());
    auto found = lease.value()->snapshot();
    if (!found) return Planned::failure(found.error());
    auto master = std::make_unique<Master>(found.value().card);
    if (master->fd < 0) return Planned::failure(ErrorInfo::ioFailure("open KMS card", errno));
    if (drmIsMaster(master->fd) != 1)
        return Planned::failure(ErrorInfo::hardwareUnavailable("dedicated HDMI requires DRM master"));
    if (drmSetClientCap(master->fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0)
        return Planned::failure(ErrorInfo::ioFailure("enable DRM atomic modesetting", errno));
    auto snapshot = lease.value()->snapshot();
    if (!snapshot) return Planned::failure(snapshot.error());
    const auto& port = snapshot.value();
    if (port.card != found.value().card || port.connection != DRM_MODE_CONNECTED || !port.active)
        return Planned::failure(ErrorInfo::hardwareUnavailable("no active mode on the reserved HDMI connector"));
    const auto& mode = *port.active;
    if (int64_t(width) * mode.vdisplay != int64_t(height) * mode.hdisplay)
        return Planned::failure(ErrorInfo::unsupported("presentation needs a planned aspect conversion"));
    // Do not replace a bound plane. It may be the console framebuffer.
    std::optional<std::uint64_t> occupiedTop;
    for (const auto& route : port.routes) {
        if (route.crtcId != port.activeCrtcId || route.boundCrtcId != port.activeCrtcId) continue;
        if (!route.zPosition)
            return Planned::failure(ErrorInfo::unsupported("active KMS plane has unknown stacking order"));
        if (!occupiedTop || *route.zPosition > *occupiedTop) occupiedTop = route.zPosition;
    }
    const auto candidate = std::find_if(port.routes.begin(), port.routes.end(), [&](const auto& route) {
        return route.crtcId == port.activeCrtcId && !route.boundCrtcId &&
            (!occupiedTop || (route.zPosition && *route.zPosition > *occupiedTop)) &&
            std::find(route.formats.begin(), route.formats.end(), DRM_FORMAT_NV12) != route.formats.end();
    });
    if (candidate == port.routes.end())
        return Planned::failure(ErrorInfo::hardwareUnavailable("no visible unbound NV12 plane above active CRTC layers"));
    const DrmPlanePlacement placement{candidate->crtcId, candidate->planeId,
        static_cast<unsigned>(width), static_cast<unsigned>(height), 0, 0, mode.hdisplay, mode.vdisplay};
    return Planned::success(std::make_unique<DrmTarget>(std::move(lease).value(),
        std::move(master), placement, DRM_FORMAT_NV12));
}
} // namespace media::display
