#include "DrmPresentationTarget.h"
#include "DrmFramePresenter.h"
#include "DrmPortLease.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"

#include <drm_fourcc.h>

namespace media::display {
namespace {
using Target = ffmpeg::graph::VideoPresentationTarget;
using Wait = ffmpeg::graph::MediaPresentationWait;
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

using Route = Result<std::unique_ptr<Scanout>, DrmScanoutFailure>;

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
        : m_lease(std::move(lease)), m_scanout(std::move(scanout)), m_width(width), m_height(height),
          m_wait(m_scanout ? Wait::None : Wait::Disconnected) {}

    bool submitted() const noexcept override { return m_wait == Wait::None; }
    Wait waitReason() const noexcept override { return m_wait; }

    Status submit(const ffmpeg::graph::MediaBufferRef& frame, bool refresh) override
    {
        // Keep the two pinned buffers and their route until detachment succeeds.
        if (m_wait == Wait::Retirement) {
            if (refresh) disconnect();
            if (m_wait == Wait::Retirement) return Status::success();
        }
        if (refresh) {
            auto current = m_lease->snapshot();
            if (!current) return Status::failure(current.error());
            if (current.value().connection == DRM_MODE_DISCONNECTED) {
                disconnect();
                return Status::success();
            }
            if (!m_scanout) {
                auto planned = planScanout(*m_lease, m_width, m_height);
                if (!planned) {
                    const auto& failure = planned.error();
                    if (failure.wait == Wait::None) return Status::failure(failure.error);
                    defer(failure.wait, failure.error);
                    return Status::success();
                }
                m_scanout = std::move(planned).value();
                m_wait = m_scanout ? Wait::None : Wait::Disconnected;
            }
        }
        if (!m_scanout) return Status::success();
        auto status = m_scanout->submit(frame);
        if (!status && status.error().code == ErrorCode::IoFailure) {
            auto current = m_lease->snapshot();
            if (current && current.value().connection == DRM_MODE_DISCONNECTED) {
                disconnect();
                return Status::success();
            }
        }
        return status;
    }

    Status clear() override { return m_scanout ? m_scanout->clear() : Status::success(); }

private:
    void defer(Wait reason, const ErrorInfo& error)
    {
        using namespace ffmpeg::graph;
        if (m_wait != reason)
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                "presentation deferred port_id=" + m_lease->portId() +
                " wait_reason=" + mediaPresentationWaitName(reason) + " error=" + error.describe());
        m_wait = reason;
    }

    void disconnect()
    {
        // This path is entered only after confirming a physical disconnect. A
        // failed cleanup remains due on every refresh and is reported by stop.
        if (auto status = clear(); !status) {
            defer(Wait::Retirement, status.error());
            return;
        }
        m_scanout.reset();
        m_wait = Wait::Disconnected;
    }
    std::unique_ptr<DrmPortLease> m_lease;
    std::unique_ptr<Scanout> m_scanout;
    const int m_width;
    const int m_height;
    Wait m_wait;
};
} // namespace

Planned planDrmPresentation(const std::string& portId, int width, int height, AVPixelFormat format)
{
    if (format != AV_PIX_FMT_NV12 || width <= 0 || height <= 0)
        return Planned::failure(ErrorInfo::unsupported("unverified DRM presentation source layout"));
    auto lease = DrmPortLease::acquire(portId);
    if (!lease) return Planned::failure(lease.error());
    auto route = planScanout(*lease.value(), width, height);
    if (!route) return Planned::failure(route.error().error);
    return Planned::success(std::make_unique<DrmTarget>(std::move(lease).value(),
        std::move(route).value(), width, height));
}
} // namespace media::display
