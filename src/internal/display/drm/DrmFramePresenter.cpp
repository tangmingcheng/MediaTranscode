#include "DrmFramePresenter.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoFrameReadiness.h"
#include <algorithm>
#include <cstdio>

namespace media::display {
using ffmpeg::graph::FFmpegFrameView;
using ffmpeg::graph::MediaBufferRef;

Status DrmFramePresenter::Slot::retire()
{
    auto status = framebuffer.release();
    if (status) owner.reset();
    return status;
}

Status DrmFramePresenter::import(Slot& slot, const MediaBufferRef& buffer)
{
    const auto& placement = m_route->placement();
    const AVFrame* frame = buffer ? FFmpegFrameView::frame(buffer) : nullptr;
    if (!frame || !FFmpegFrameView::payloadCredit(buffer) ||
        frame->width <= 0 || frame->height <= 0 ||
        static_cast<unsigned>(frame->width) != placement.sourceWidth ||
        static_cast<unsigned>(frame->height) != placement.sourceHeight)
        return Status::failure(ErrorInfo::invalidArgument("uncredited or incompatible KMS source frame"));
    if (const auto* readiness = FFmpegFrameView::readiness(buffer)) {
        if (auto ready = readiness->ensureCompleted(); !ready) return ready;
    }
    // An AVFrame reference alone would let the graph reclaim the allocation
    // credit while the scanout engine is still reading the DMA buffer.
    slot.owner = buffer;
    auto status = slot.framebuffer.importLinear(m_route->fd(), m_route->imports(), *frame, placement.format);
    if (!status && !slot.framebuffer.id()) slot.owner.reset();
    return status;
}

DrmCommitStatus DrmFramePresenter::present(const MediaBufferRef& buffer,
    ffmpeg::graph::MediaPresentationReceipt& receipt)
{
    using Wait = ffmpeg::graph::MediaPresentationWait;
    auto* next = m_active == &m_slots.front() ? &m_slots.back() : &m_slots.front();
    if (auto clean = next->retire(); !clean)
        return DrmCommitStatus::failure({clean.error(), Wait::None});
    if (auto imported = import(*next, buffer); !imported)
        return DrmCommitStatus::failure({imported.error(), Wait::None});
    if (auto shown = m_commit.present(next->framebuffer, !m_active, receipt); !shown) return shown;
    // A successful blocking atomic commit has retired the previous scanout.
    auto* previous = m_active;
    m_active = next;
    if (previous) {
        if (auto clean = previous->retire(); !clean)
            return DrmCommitStatus::failure({clean.error(), Wait::None});
    }
    return DrmCommitStatus::success();
}

Status DrmFramePresenter::stop()
{
    if (m_active) {
        if (auto detached = m_commit.detach(m_active->framebuffer); !detached) return detached;
        m_active = nullptr;
    }
    auto result = Status::success();
    for (auto& slot : m_slots) {
        auto retired = slot.retire();
        if (result && !retired) result = std::move(retired);
    }
    return result;
}

DrmFramePresenter::~DrmFramePresenter() noexcept
{
    // Abort can bypass node stop. RMFB by itself need not disable a CRTC we
    // activated. Retry the same ownership-checked detach before dropping the FB.
    if (!m_active && std::none_of(m_slots.begin(), m_slots.end(),
            [](const Slot& slot) { return slot.framebuffer.id() != 0; })) return;
    try {
        if (auto result = stop(); !result) {
            using namespace ffmpeg::graph;
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::Summary, MediaGraphDiagnosticPhase::RuntimeLifecycle,
                "KMS teardown failed crtc=" + std::to_string(m_route->placement().crtc) +
                " plane=" + std::to_string(m_route->placement().plane) + " error=" + result.error().describe());
        }
    } catch (...) {
        // Cleanup and diagnostics may allocate while unwinding an earlier error.
        std::fputs("KMS teardown threw during display destruction\n", stderr);
    }
}
} // namespace media::display
