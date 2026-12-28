#include "DrmPresentationTarget.h"
#include "DrmFramePresenter.h"
#include "DrmPortLease.h"

#include <drm_fourcc.h>

namespace media::display {
namespace {
using Target = ffmpeg::graph::VideoPresentationTarget;
using Planned = Result<std::unique_ptr<Target>>;

class Scanout final {
public:
    Scanout(std::unique_ptr<DrmScanoutLease> route, unsigned format)
        : m_route(std::move(route)), m_presenter(*m_route, format) {}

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
    std::unique_ptr<DrmScanoutLease> m_route;
    DrmFramePresenter m_presenter;
    bool m_ready = false;
};

using Route = Result<std::unique_ptr<Scanout>>;

Route planScanout(const DrmPortLease& lease, int width, int height)
{
    constexpr auto format = DRM_FORMAT_NV12;
    auto route = DrmScanoutLease::acquire(lease, width, height, format);
    if (!route) return Route::failure(route.error());
    if (!route.value()) return Route::success(nullptr);
    return Route::success(std::make_unique<Scanout>(std::move(route).value(), format));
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
