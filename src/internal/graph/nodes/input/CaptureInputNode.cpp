#include "internal/graph/nodes/input/CaptureInputNode.h"
#include "internal/graph/runtime/ffmpeg/FFmpegBufferFactory.h"

namespace media::ffmpeg::graph {

CaptureInputNode::CaptureInputNode(MediaNodeId id, std::unique_ptr<MediaCaptureInput> session,
                                   std::uint32_t buffers)
    : FFmpegNodeRuntime(id, MediaNodeKind::CaptureInput, "CaptureInputNode"),
      m_session(std::move(session)), m_buffers(buffers)
{
}

::media::Status CaptureInputNode::start(MediaGraphExecutionContext& context)
{
    if (!m_session) return Status::failure(ErrorInfo::notInitialized("capture session has been released"));
    const auto rate = m_session->facts().frameRate;
    if (rate.num <= 0 || rate.den <= 0)
        return Status::failure(ErrorInfo::invalidArgument("capture requires a known frame period"));
    m_framePeriod = std::chrono::nanoseconds(av_rescale(1000000000, rate.den, rate.num));
    if (auto base = FFmpegNodeRuntime::start(context); !base) return base;
    return m_session->startVideo(m_buffers);
}

Result<MediaNodeProcessResult> CaptureInputNode::onProcess(MediaGraphExecutionContext& context)
{
    using Step = Result<MediaNodeProcessResult>;
    auto frame = m_session->readVideo();
    if (!frame) {
        if (frame.error().code == ErrorCode::WouldBlock)
            return Step::success(MediaNodeProcessResult::waitingUntilInputOrDeadline(
                std::chrono::steady_clock::now() + m_framePeriod));
        return Step::failure(frame.error());
    }
    auto payload = FFmpegBufferFactory::wrapFrame(std::move(frame.value()), MediaStreamKind::Video,
                                                   MediaRuntimeLineageAllocation{});
    if (!payload) return Step::failure(payload.error());
    return processProgress(emitOutput(context, "video", payload.value()));
}

::media::Status CaptureInputNode::stop(MediaGraphExecutionContext& context)
{
    m_session.reset();
    return FFmpegNodeRuntime::stop(context);
}

void CaptureInputNode::abort(MediaGraphExecutionContext& context) noexcept
{
    m_session.reset();
    FFmpegNodeRuntime::abort(context);
}

} // namespace media::ffmpeg::graph
