#include "VideoPresentationNode.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"

namespace media::ffmpeg::graph {

VideoPresentationNode::VideoPresentationNode(MediaNodeId id,
    std::unique_ptr<VideoPresentationTarget> target)
    : FFmpegNodeRuntime(id, MediaNodeKind::VideoPresentation, "VideoPresentationNode"),
      m_target(std::move(target)) {}

Status VideoPresentationNode::start(MediaGraphExecutionContext& context)
{
    if (!m_target || !context.findInputChannel(nodeId(), "frame"))
        return Status::failure(ErrorInfo::notInitialized("presentation requires a target and frame edge"));
    m_formatPending = context.findInputChannel(nodeId(), "format") != nullptr;
    m_wait = m_target->waitReason();
    m_presented = 0;
    m_skipped = 0;
    m_skippedWaiting = 0;
    return FFmpegNodeRuntime::start(context);
}

Result<MediaNodeProcessResult> VideoPresentationNode::onProcess(MediaGraphExecutionContext& context)
{
    using Step = Result<MediaNodeProcessResult>;
    const std::string port = m_formatPending ? "format" : "frame";
    auto popped = tryPopInputOptional(context, port);
    if (!popped) return Step::failure(popped.error());
    if (!popped.value()) {
        if (context.findInputChannel(nodeId(), port)->drained())
            return processFinished(m_target->clear(VideoPresentationTarget::Reset::Stop));
        return Step::success(MediaNodeProcessResult::waiting());
    }
    const auto& buffer = *popped.value();
    if (buffer->isEof()) return processFinished(m_target->clear(VideoPresentationTarget::Reset::Stop));
    auto generationEnd = mediaEndGeneration(buffer);
    if (!generationEnd) return Step::failure(generationEnd.error());
    if (buffer->isFlush() || generationEnd.value()) {
        auto cleared = m_target->clear(VideoPresentationTarget::Reset::Flush);
        m_wait = m_target->waitReason();
        return processProgress(std::move(cleared));
    }
    if (m_formatPending) {
        m_formatPending = false;
        return processProgress();
    }
    if (!FFmpegFrameView::isFrame(buffer))
        return Step::failure(ErrorInfo::invalidArgument("presentation received non-frame data"));
    auto result = m_target->submit(buffer, m_refresh.exchange(false));
    if (!result) return Step::failure(result.error());
    m_wait = m_target->waitReason();
    if (m_target->submitted()) ++m_presented;
    else if (m_wait != MediaPresentationWait::None) ++m_skippedWaiting;
    else ++m_skipped;
    return processProgress();
}

Status VideoPresentationNode::stop(MediaGraphExecutionContext& context)
{
    auto cleared = m_target ? m_target->clear(VideoPresentationTarget::Reset::Stop) : Status::success();
    auto stopped = FFmpegNodeRuntime::stop(context);
    return cleared ? stopped : cleared;
}

void VideoPresentationNode::abort(MediaGraphExecutionContext& context) noexcept
{
    m_target.reset();
    FFmpegNodeRuntime::abort(context);
}
} // namespace media::ffmpeg::graph
