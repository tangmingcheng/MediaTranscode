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
    const AVFrame* frame = buffer ? FFmpegFrameView::frame(buffer) : nullptr;
    if (!frame || !FFmpegFrameView::payloadCredit(buffer) ||
        frame->width <= 0 || frame->height <= 0 ||
        static_cast<unsigned>(frame->width) != m_placement.sourceWidth ||
        static_cast<unsigned>(frame->height) != m_placement.sourceHeight)
        return Status::failure(ErrorInfo::invalidArgument("uncredited or incompatible KMS source frame"));
    if (const auto* readiness = FFmpegFrameView::readiness(buffer)) {
        if (auto ready = readiness->ensureCompleted(); !ready) return ready;
    }
    // An AVFrame reference alone would let the graph reclaim the allocation
    // credit while the scanout engine is still reading the DMA buffer.
    slot.owner = buffer;
    auto status = slot.framebuffer.importLinear(m_route.fd(), m_route.imports(), *frame, m_fourcc);
    if (!status && !slot.framebuffer.id()) slot.owner.reset();
    return status;
}

Status DrmFramePresenter::prepare(const MediaBufferRef& buffer)
{
    if (m_active) return Status::failure(ErrorInfo::invalidArgument("KMS presenter already active"));
    m_checked = false;
    if (auto clean = m_first.retire(); !clean) return clean;
    if (auto imported = import(m_first, buffer); !imported) return imported;
    auto check = m_commit.check(m_first.framebuffer);
    auto retired = m_first.retire();
    if (!check) return check;
    if (!retired) return retired;
    m_checked = true;
    return Status::success();
}

Status DrmFramePresenter::present(const MediaBufferRef& buffer)
{
    if (!m_checked) return Status::failure(ErrorInfo::notInitialized("KMS plane not checked"));
    auto* next = m_active == &m_first ? &m_second : &m_first;
    if (auto clean = next->retire(); !clean) return clean;
    if (auto imported = import(*next, buffer); !imported) return imported;
    if (auto shown = m_commit.present(next->framebuffer); !shown) {
        m_checked = false;
        return shown;
    }
    // A successful blocking atomic commit has retired the previous scanout.
    auto* previous = m_active;
    m_active = next;
    return previous ? previous->retire() : Status::success();
}

Status DrmFramePresenter::stop()
{
    m_checked = false;
    if (m_active) {
        if (auto detached = m_commit.detach(); !detached) return detached;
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
