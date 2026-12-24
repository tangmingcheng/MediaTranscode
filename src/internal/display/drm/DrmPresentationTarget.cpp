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

class Scanout final {
public:
    Scanout(std::unique_ptr<Master> master,
              DrmPlanePlacement placement, unsigned format)
        : m_master(std::move(master)),
          m_presenter(m_master->fd, placement, format) {}

    Status submit(const ffmpeg::graph::MediaBufferRef& frame)
    {
        if (!m_ready) {
            if (auto prepared = m_presenter.prepare(frame); !prepared) return prepared;
            m_ready = true;
        }
        return m_presenter.present(frame);
    }
    Status clear()
    {
        m_ready = false;
        return m_presenter.stop();
    }
private:
    std::unique_ptr<Master> m_master;
    DrmFramePresenter m_presenter;
    bool m_ready = false;
};

using Route = Result<std::unique_ptr<Scanout>>;

Route planScanout(const DrmPortLease& lease, int width, int height)
{
    auto found = lease.snapshot();
    if (!found) return Route::failure(found.error());
    if (found.value().connection == DRM_MODE_DISCONNECTED) return Route::success(nullptr);
    auto master = std::make_unique<Master>(found.value().card);
    if (master->fd < 0) return Route::failure(ErrorInfo::ioFailure("open KMS card", errno));
    // A successful authentication probe does not establish ownership on vendor kernels.
    if (drmSetMaster(master->fd) != 0)
        return Route::failure(ErrorInfo::ioFailure("dedicated HDMI requires DRM master", errno));
    if (drmSetClientCap(master->fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0)
        return Route::failure(ErrorInfo::ioFailure("enable DRM atomic modesetting", errno));
    auto snapshot = lease.snapshot();
    if (!snapshot) return Route::failure(snapshot.error());
    const auto& port = snapshot.value();
    if (port.card != found.value().card || port.connection != DRM_MODE_CONNECTED || !port.active)
        return Route::failure(ErrorInfo::hardwareUnavailable("no active mode on the reserved HDMI connector"));
    const auto& mode = *port.active;
    if (int64_t(width) * mode.vdisplay != int64_t(height) * mode.hdisplay)
        return Route::failure(ErrorInfo::unsupported("presentation needs a planned aspect conversion"));
    // Do not replace a bound plane. It may be the console framebuffer.
    std::optional<std::uint64_t> occupiedTop;
    for (const auto& route : port.routes) {
        if (route.crtcId != port.activeCrtcId || route.boundCrtcId != port.activeCrtcId) continue;
        if (!route.zPosition)
            return Route::failure(ErrorInfo::unsupported("active KMS plane has unknown stacking order"));
        if (!occupiedTop || *route.zPosition > *occupiedTop) occupiedTop = route.zPosition;
    }
    const auto candidate = std::find_if(port.routes.begin(), port.routes.end(), [&](const auto& route) {
        return route.crtcId == port.activeCrtcId && !route.boundCrtcId &&
            (!occupiedTop || (route.zPosition && *route.zPosition > *occupiedTop)) &&
            std::find(route.formats.begin(), route.formats.end(), DRM_FORMAT_NV12) != route.formats.end();
    });
    if (candidate == port.routes.end())
        return Route::failure(ErrorInfo::hardwareUnavailable("no visible unbound NV12 plane above active CRTC layers"));
    const DrmPlanePlacement placement{candidate->crtcId, candidate->planeId,
        static_cast<unsigned>(width), static_cast<unsigned>(height), 0, 0, mode.hdisplay, mode.vdisplay};
    return Route::success(std::make_unique<Scanout>(std::move(master), placement, DRM_FORMAT_NV12));
}

class DrmTarget final : public Target {
public:
    DrmTarget(std::unique_ptr<DrmPortLease> lease, std::unique_ptr<Scanout> scanout,
              int width, int height)
        : m_lease(std::move(lease)), m_scanout(std::move(scanout)), m_width(width), m_height(height) {}

    bool submitted() const noexcept override { return !waiting(); }
    bool waiting() const noexcept override { return !m_scanout; }

    Status submit(const ffmpeg::graph::MediaBufferRef& frame, bool refresh) override
    {
        if (refresh) {
            auto current = m_lease->snapshot();
            if (!current) return Status::failure(current.error());
            if (current.value().connection == DRM_MODE_DISCONNECTED) return disconnect();
            if (!m_scanout) {
                auto planned = planScanout(*m_lease, m_width, m_height);
                if (!planned) return Status::failure(planned.error());
                m_scanout = std::move(planned).value();
            }
        }
        if (!m_scanout) return Status::success();
        auto status = m_scanout->submit(frame);
        if (!status) {
            auto current = m_lease->snapshot();
            if (current && current.value().connection == DRM_MODE_DISCONNECTED)
                return disconnect();
        }
        return status;
    }

    Status clear() override { return m_scanout ? m_scanout->clear() : Status::success(); }

private:
    Status disconnect()
    {
        auto status = clear();
        m_scanout.reset();
        return status;
    }
    std::unique_ptr<DrmPortLease> m_lease;
    std::unique_ptr<Scanout> m_scanout;
    const int m_width;
    const int m_height;
};
} // namespace

Planned planDrmPresentation(const std::string& portId, int width, int height, AVPixelFormat format)
{
    if (format != AV_PIX_FMT_NV12 || width <= 0 || height <= 0)
        return Planned::failure(ErrorInfo::unsupported("unverified DRM presentation source layout"));
    auto lease = DrmPortLease::acquire(portId);
    if (!lease) return Planned::failure(lease.error());
    auto route = planScanout(*lease.value(), width, height);
    if (!route) return Planned::failure(route.error());
    return Planned::success(std::make_unique<DrmTarget>(std::move(lease).value(),
        std::move(route).value(), width, height));
}
} // namespace media::display
