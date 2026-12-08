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
    const auto& facts = m_session->facts();
    InputFormatContextPtr format(avformat_alloc_context());
    CodecContextPtr codec(avcodec_alloc_context3(nullptr));
    if (!format || !codec) return Status::failure(ErrorInfo::allocationFailed("capture stream metadata"));
    auto* stream = avformat_new_stream(format.get(), nullptr);
    if (!stream) return Status::failure(ErrorInfo::allocationFailed("capture video stream"));
    codec->codec_type = AVMEDIA_TYPE_VIDEO;
    codec->codec_id = AV_CODEC_ID_RAWVIDEO;
    codec->width = facts.width;
    codec->height = facts.height;
    codec->pix_fmt = facts.pixelFormat;
    codec->pkt_timebase = facts.timestampTimeBase;
    codec->framerate = facts.frameRate;
    stream->time_base = codec->pkt_timebase;
    stream->avg_frame_rate = facts.frameRate;
    const int copied = avcodec_parameters_from_context(stream->codecpar, codec.get());
    if (copied < 0) return Status::failure(ErrorInfo::ffmpegFailure("capture stream parameters", copied));
    if (facts.audio) {
        auto* audio = avformat_new_stream(format.get(), nullptr);
        if (!audio) return Status::failure(ErrorInfo::allocationFailed("capture audio stream"));
        audio->codecpar->codec_type = AVMEDIA_TYPE_AUDIO;
        audio->codecpar->codec_id = facts.audio->pcmCodec();
        audio->codecpar->format = facts.audio->format;
        audio->codecpar->sample_rate = facts.audio->sampleRate;
        av_channel_layout_default(&audio->codecpar->ch_layout, facts.audio->channels);
        audio->time_base = {1, facts.audio->sampleRate};
    }
    auto formatBuffer = FFmpegBufferFactory::wrapInputFormatContext(std::move(format));
    if (!formatBuffer) return Status::failure(formatBuffer.error());
    auto codecBuffer = FFmpegBufferFactory::wrapCodecContext(std::move(codec), std::nullopt);
    if (!codecBuffer) return Status::failure(codecBuffer.error());
    m_format = std::move(formatBuffer.value());
    m_sourceCodec = std::move(codecBuffer.value());
    return m_session->startVideo(m_buffers);
}

Result<MediaNodeProcessResult> CaptureInputNode::onProcess(MediaGraphExecutionContext& context)
{
    using Step = Result<MediaNodeProcessResult>;
    if (m_format) return processProgress(emitOutput(context, "format", std::exchange(m_format, {})));
    if (m_sourceCodec) return processProgress(emitOutput(context, "source_codec", std::exchange(m_sourceCodec, {})));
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
