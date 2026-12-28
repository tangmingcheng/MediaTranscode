#include "DrmFramePresenter.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoFrameReadiness.h"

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

DrmCommitStatus DrmFramePresenter::present(const MediaBufferRef& buffer)
{
    using Wait = ffmpeg::graph::MediaPresentationWait;
    auto* next = m_active == &m_first ? &m_second : &m_first;
    if (auto clean = next->retire(); !clean)
        return DrmCommitStatus::failure({clean.error(), Wait::None});
    if (auto imported = import(*next, buffer); !imported)
        return DrmCommitStatus::failure({imported.error(), Wait::None});
    if (auto shown = m_commit.present(next->framebuffer, !m_active); !shown) return shown;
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
    auto first = m_first.retire();
    auto second = m_second.retire();
    return first ? second : first;
}

// Explicit stop reports driver errors. On exceptional teardown each owned FB
// is removed before the corresponding graph reference is released.
DrmFramePresenter::~DrmFramePresenter() = default;
} // namespace media::display
