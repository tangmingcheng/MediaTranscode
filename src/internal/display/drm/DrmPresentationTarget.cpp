#include "DrmPresentationTarget.h"
#include "DrmFramePresenter.h"
#include "DrmPortLease.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"

#include <drm_fourcc.h>
#include <utility>

namespace media::display {
namespace {
using Target = ffmpeg::graph::VideoPresentationTarget;
using Wait = ffmpeg::graph::MediaPresentationWait;
using Planned = Result<std::unique_ptr<Target>>;

using Route = Result<std::unique_ptr<DrmFramePresenter>, DrmScanoutFailure>;

Route planScanout(DrmPortLease& lease, int width, int height)
{
    auto route = DrmScanoutLease::acquire(lease, width, height, DRM_FORMAT_NV12);
    if (!route) return Route::failure(route.error());
    if (!route.value()) return Route::success(nullptr);
    return Route::success(std::make_unique<DrmFramePresenter>(std::move(route).value()));
}

class DrmTarget final : public Target {
public:
    DrmTarget(std::unique_ptr<DrmPortLease> lease, std::unique_ptr<DrmFramePresenter> scanout,
              int width, int height)
        : m_lease(std::move(lease)), m_scanout(std::move(scanout)), m_width(width), m_height(height),
          m_wait(m_scanout ? Wait::None : Wait::Disconnected) {}

    Wait waitReason() const noexcept override { return m_wait; }

    Status refresh(Refresh reason) override
    {
        // Keep the pinned buffers and route until detachment succeeds.
        if (m_wait == Wait::Retirement) {
            disconnect();
            if (m_wait == Wait::Retirement) return Status::success();
        }
        auto current = m_lease->connection();
        if (!current || current.value() == DRM_MODE_UNKNOWNCONNECTION) {
            defer(Wait::Topology, current ? ErrorInfo::hardwareUnavailable("HDMI connection unknown")
                                          : current.error());
            return Status::success();
        }
        if (current.value() == DRM_MODE_DISCONNECTED) {
            disconnect();
            return Status::success();
        }
        if (m_scanout && m_wait == Wait::Topology)
            m_wait = m_scanout->active() ? Wait::None : Wait::Media;
        if (!m_scanout) {
            if (reason == Refresh::Idle) {
                m_wait = Wait::Media;
                return Status::success();
            }
            auto planned = planScanout(*m_lease, m_width, m_height);
            if (!planned) {
                const auto& failure = planned.error();
                if (failure.wait == Wait::None) return Status::failure(failure.error);
                defer(failure.wait, failure.error);
                return Status::success();
            }
            m_scanout = std::move(planned).value();
            if (!m_scanout) m_wait = Wait::Disconnected;
        }
        return Status::success();
    }

    Status submit(const ffmpeg::graph::MediaBufferRef& frame,
                  ffmpeg::graph::MediaPresentationReceipt& receipt) override
    {
        if (!m_scanout || m_wait == Wait::Retirement || m_wait == Wait::Topology) return Status::success();
        auto status = m_scanout->present(frame, receipt);
        if (status) {
            receipt.completed = true;
            m_wait = Wait::None;
            return Status::success();
        }
        const auto& failure = status.error();
        if (failure.error.code == ErrorCode::IoFailure) {
            auto current = m_lease->connection();
            if (current && current.value() == DRM_MODE_DISCONNECTED) {
                disconnect();
                return Status::success();
            }
        }
        // A newly attached display may fail the actual FB test despite matching
        // the advertised plane format. Never switch another output to recover it.
        if (m_wait != Wait::None && failure.wait != Wait::None && !m_scanout->active()) {
            if (auto cleaned = m_scanout->stop(); !cleaned) return cleaned;
            m_scanout.reset();
            defer(failure.wait, failure.error);
            return Status::success();
        }
        return Status::failure(failure.error);
    }

    Status clear(Reset reason) override
    {
        if (!m_scanout) return Status::success();
        auto status = m_scanout->stop();
        // Flush continues the stream. A confirmed disconnect may still be
        // retiring on the next refresh. EOS and stop must surface any error.
        if (reason == Reset::Stop) return status;
        if (m_wait != Wait::Retirement) {
            if (status || status.error().code != ErrorCode::IoFailure) return status;
            auto current = m_lease->connection();
            if (!current || current.value() != DRM_MODE_DISCONNECTED) return status;
        }
        finishRetirement(std::move(status));
        return Status::success();
    }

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
        finishRetirement(m_scanout ? m_scanout->stop() : Status::success());
    }

    void finishRetirement(Status status)
    {
        // This path is entered only after confirming a physical disconnect. A
        // failed cleanup remains due on every refresh and is reported by stop.
        if (!status) {
            defer(Wait::Retirement, status.error());
            return;
        }
        m_scanout.reset();
        m_wait = Wait::Disconnected;
    }
    std::unique_ptr<DrmPortLease> m_lease;
    std::unique_ptr<DrmFramePresenter> m_scanout;
    const int m_width;
    const int m_height;
    Wait m_wait;
};
} // namespace

Planned planDrmPresentation(std::unique_ptr<DrmPortLease> lease, int width, int height, AVPixelFormat format)
{
    if (format != AV_PIX_FMT_NV12 || width <= 0 || height <= 0)
        return Planned::failure(ErrorInfo::unsupported("unverified DRM presentation source layout"));
    if (!lease) return Planned::failure(ErrorInfo::notInitialized("missing prepared DRM port"));
    auto route = planScanout(*lease, width, height);
    if (!route) return Planned::failure(route.error().error);
    return Planned::success(std::make_unique<DrmTarget>(std::move(lease),
        std::move(route).value(), width, height));
}
} // namespace media::display
