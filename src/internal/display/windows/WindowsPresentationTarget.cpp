#include "internal/display/windows/WindowsPresentationTarget.h"
#include "internal/graph/planner/realtime/MediaPacketPresentationSource.h"
#include "internal/graph/planner/realtime/MediaWindowsPresentationPlan.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"

#include <utility>

namespace media::display {
namespace {
using namespace ffmpeg::graph;
using Planned = Result<std::unique_ptr<VideoPresentationTarget>>;

class WindowsTarget final : public VideoPresentationTarget {
public:
    WindowsTarget(MediaWindowsPresentationPlan plan, double aspect)
        : m_plan(std::move(plan)), m_aspect(aspect) {}

    MediaPresentationWait waitReason() const noexcept override { return m_wait; }

    Status clear(Reset) override { return suspend(MediaPresentationWait::Topology); }

    Status suspend(MediaPresentationWait reason)
    {
        m_wait = reason;
        m_chain.reset();
        m_mode.reset();
        return Status::success();
    }

    Status refreshDesktop(bool initial, Refresh reason)
    {
        auto snapshot = m_plan.lease->snapshot();
        if (!snapshot) return Status::failure(snapshot.error());
        if (!snapshot.value() || !snapshot.value()->connected)
            return suspend(MediaPresentationWait::Disconnected);
        const auto& port = *snapshot.value();
        if (!port.active) return suspend(MediaPresentationWait::Inactive);
        const auto id = m_plan.device.identity();
        if (id.low != port.adapter.low || id.high != port.adapter.high)
            return Status::failure(ErrorInfo::hardwareUnavailable("HDMI adapter changed after preparation"));
        if (!initial && port.active->cloned) return suspend(MediaPresentationWait::Controller);
        if (m_chain && !m_chain->invalidated() && m_mode == port.active) return Status::success();
        if (reason == Refresh::Idle) return suspend(MediaPresentationWait::Media);
        if (auto status = suspend(MediaPresentationWait::Topology); !status) return status;
        auto opened = m_plan.openDesktop(*port.active);
        if (!opened) return Status::failure(opened.error());
        m_mode = port.active;
        m_chain = std::move(opened).value();
        m_wait = MediaPresentationWait::None;
        m_viewport = m_plan.fitViewport(*m_mode, m_aspect);
        return Status::success();
    }

    Status refresh(Refresh reason) override { return refreshDesktop(false, reason); }

    Status submit(const MediaBufferRef& buffer, MediaPresentationReceipt& receipt) override
    {
        if (m_chain && m_chain->invalidated()) {
            if (auto status = refreshDesktop(false, Refresh::Frame); !status) return status;
        }
        if (!m_chain) return Status::success();
        const auto* frame = FFmpegFrameView::frame(buffer);
        if (!frame || MediaPresentationSurface::read(m_plan.surface.format, *frame) != m_plan.surface)
            return Status::failure(ErrorInfo::unsupported("HDMI frame colorimetry changed"));
        if (auto status = m_plan.textures->transfer(buffer); !status) return status;
        m_plan.renderer->draw(m_chain->target(), m_viewport, m_plan.textures->luma(), m_plan.textures->chroma());
        auto result = m_chain->present(receipt);
        if (!result) return Status::failure(result.error());
        if (result.value() == WindowsPresentResult::TopologyChanged) return suspend(MediaPresentationWait::Topology);
        receipt.completed = result.value() == WindowsPresentResult::Submitted;
        return Status::success();
    }

private:
    MediaWindowsPresentationPlan m_plan;
    double m_aspect;
    std::optional<WindowsDesktopMode> m_mode;
    D3D11_VIEWPORT m_viewport{};
    std::unique_ptr<WindowsSwapChain> m_chain;
    MediaPresentationWait m_wait{MediaPresentationWait::Topology};
};
} // namespace

Planned planWindowsPresentation(const std::string& port, const ffmpeg::graph::MediaPacketPresentationSource& source)
{
    const auto& stream = source.stream;
    const auto sar = stream.sampleAspectRatio;
    if (!source.decoder || sar.num <= 0 || sar.den <= 0)
        return Planned::failure(ErrorInfo::invalidArgument("Desktop display requires prepared decoder and verified SAR"));
    auto plan = ffmpeg::graph::MediaWindowsPresentationPlan::prepare(
        port, stream.width, stream.height, source.surface, *source.decoder);
    if (!plan) return Planned::failure(plan.error());
    const auto aspect = (double(stream.width) * sar.num) / (double(stream.height) * sar.den);
    auto target = std::make_unique<WindowsTarget>(std::move(plan).value(), aspect);
    if (auto status = target->refreshDesktop(true, VideoPresentationTarget::Refresh::Frame); !status) return Planned::failure(status.error());
    return Planned::success(std::move(target));
}
} // namespace media::display
