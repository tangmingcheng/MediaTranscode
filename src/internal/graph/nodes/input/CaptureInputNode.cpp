#include "internal/graph/nodes/input/CaptureInputNode.h"
#include "internal/graph/runtime/ffmpeg/FFmpegBufferFactory.h"
#include "internal/graph/runtime/ffmpeg/MediaFramePayloadFootprint.h"
#include "internal/graph/runtime/buffer/MediaSourceClockStateBuffer.h"
#include "internal/graph/runtime/lifecycle/MediaInputActivity.h"
#include "internal/graph/runtime/buffer/FFmpegFrameBuffer.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include <algorithm>

namespace media::ffmpeg::graph {

CaptureInputNode::CaptureInputNode(MediaNodeId id, std::unique_ptr<MediaCaptureInput> session,
                                   std::uint32_t buffers, bool copyVideoToGraph, std::optional<int> audioBlock,
                                   std::optional<std::uint64_t> initialGeneration)
    : FFmpegNodeRuntime(id, MediaNodeKind::CaptureInput, "CaptureInputNode"),
      m_session(std::move(session)), m_buffers(buffers), m_copyVideoToGraph(copyVideoToGraph), m_audioBlock(audioBlock),
      m_generation(initialGeneration)
{
}

::media::Status CaptureInputNode::start(MediaGraphExecutionContext& context)
{
    if (!m_session) return Status::failure(ErrorInfo::notInitialized("capture session has been released"));
    const auto rate = m_session->facts().frameRate;
    if (rate.num <= 0 || rate.den <= 0)
        return Status::failure(ErrorInfo::invalidArgument("capture requires a known frame period"));
    m_framePeriod = std::chrono::nanoseconds(av_rescale(1000000000, rate.den, rate.num));
    m_pollDeadline = std::chrono::steady_clock::now();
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
        facts.audio->describe(*audio->codecpar);
        audio->time_base = facts.audio->timestampTimeBase();
    }
    auto formatBuffer = FFmpegBufferFactory::wrapInputFormatContext(std::move(format));
    if (!formatBuffer) return Status::failure(formatBuffer.error());
    m_format = std::move(formatBuffer.value());
    if (context.findOutputChannel(nodeId(), "source_codec")) {
        auto codecBuffer = FFmpegBufferFactory::wrapCodecContext(std::move(codec), std::nullopt);
        if (!codecBuffer) return Status::failure(codecBuffer.error());
        m_sourceCodec = std::move(codecBuffer.value());
    }
    auto started = m_session->startVideo(m_buffers);
    if (!started || !m_audioBlock) return started;
    if (!facts.audio || *m_audioBlock <= 0 || *m_audioBlock > facts.audio->periodSamples)
        return Status::failure(ErrorInfo::invalidArgument("planned audio block exceeds prepared PCM contract"));
    const auto audioPeriod = std::chrono::nanoseconds(av_rescale(1000000000, *m_audioBlock, facts.audio->sampleRate));
    m_framePeriod = std::min(m_framePeriod, audioPeriod);
    return Status::success();
}

Result<MediaNodeProcessResult> CaptureInputNode::onProcess(MediaGraphExecutionContext& context)
{
    using Step = Result<MediaNodeProcessResult>;
    if (m_format) return processProgress(emitOutput(context, "format", std::exchange(m_format, {})));
    if (m_sourceCodec) return processProgress(emitOutput(context, "source_codec", std::exchange(m_sourceCodec, {})));
    if (m_generation && !m_clockPublished) {
        auto clock = makeMediaBufferRef<MediaSourceClockStateBuffer>(
            MediaSourceClockReadiness::Locked, *m_generation, false, std::nullopt);
        auto published = emitOutput(context, "clock", clock);
        if (published) m_clockPublished = true;
        return processProgress(published);
    }
    bool audio = m_audioStarted && m_audioFirst;
    const int tracks = m_audioStarted ? 2 : 1;
    for (int index = 0; index < tracks; ++index, audio = !audio) {
        const auto kind = audio ? MediaStreamKind::Audio : MediaStreamKind::Video;
        auto reservation = context.reservePayload(nodeId(), kind, MediaPayloadKind::Frame);
        if (!reservation) return Step::failure(reservation.error());
        using Clock = CaptureTiming::Clock;
        const auto beforeRead = Clock::now();
        std::optional<std::int64_t> videoIngress;
        auto frame = [&]() -> Result<FramePtr> {
            if (audio) return m_session->readAudio(*m_audioBlock);
            auto video = m_session->readVideo();
            if (!video) return Result<FramePtr>::failure(video.error());
            videoIngress = video.value().receivedAtNs;
            return Result<FramePtr>::success(std::move(video.value().frame));
        }();
        if (!frame) {
            if (frame.error().code == ErrorCode::WouldBlock) continue;
            return Step::failure(frame.error());
        }
        const auto afterRead = Clock::now();
        const auto timeBase = frame.value()->time_base;
        const auto& facts = m_session->facts();
        const auto expected = audio ? facts.audio->timestampTimeBase() : facts.timestampTimeBase;
        if (timeBase.num <= 0 || timeBase.den <= 0 || av_cmp_q(timeBase, expected) != 0 ||
            frame.value()->pts == AV_NOPTS_VALUE || frame.value()->duration <= 0)
            return Step::failure(ErrorInfo::invalidArgument("capture frame differs from its planned timeline"));
        const auto activity = context.inputActivity();
        if (!activity) return Step::failure(ErrorInfo::notInitialized(
            "Capture input requires runtime activity evidence"));
        activity->observe(std::chrono::duration_cast<std::chrono::nanoseconds>(
            afterRead.time_since_epoch()).count());
        // STREAMON can precede the first locked picture by several frame periods.
        // Arm PCM at that first picture so the startup store only retains overlapping media.
        if (m_audioBlock && !m_audioStarted) {
            if (auto started = m_session->startAudio(); !started) return Step::failure(started.error());
            m_audioStarted = true;
        }
        MediaTimeDescriptor time;
        time.timeBase = {timeBase.num, timeBase.den};
        time.realtimeClockDriven = true;
        if (!audio) time.frameRate = {facts.frameRate.num, facts.frameRate.den};
        if (!audio && m_copyVideoToGraph) {
            const auto& source = *frame.value();
            const auto beforeAllocation = Clock::now();
            FramePtr owned(av_frame_alloc());
            if (!owned) return Step::failure(ErrorInfo::allocationFailed("capture retention frame"));
            owned->format = source.format;
            owned->width = source.width;
            owned->height = source.height;
            int result = av_frame_get_buffer(owned.get(), 0);
            const auto beforeCopy = Clock::now();
            if (result >= 0) result = av_frame_copy(owned.get(), &source);
            if (result >= 0) result = av_frame_copy_props(owned.get(), &source);
            if (result < 0) return Step::failure(ErrorInfo::ffmpegFailure("copy capture frame for retention", result));
            const auto beforeRelease = Clock::now();
            frame.value() = std::move(owned);
            const auto released = Clock::now();
            auto& t = m_timing;
            t.read += afterRead - beforeRead;
            t.allocate += beforeCopy - beforeAllocation;
            t.copy += beforeRelease - beforeCopy;
            t.release += released - beforeRelease;
            if (t.frames)
                t.peakBetweenLeases = std::max(t.peakBetweenLeases, afterRead - t.lastRelease);
            t.lastRelease = released;
            ++t.frames;
            const auto lease = released - afterRead;
            t.peakLease = std::max(t.peakLease, lease);
            if (lease > std::chrono::nanoseconds(av_rescale(1000000000, facts.frameRate.den, facts.frameRate.num)))
                ++t.overPeriod;
        }
        auto footprint = MediaFramePayloadFootprint::logicalBytes(*frame.value(), kind);
        if (!footprint) return Step::failure(footprint.error());
        if (auto status = reservation.value().shrinkToActual(footprint.value()); !status)
            return Step::failure(status.error());
        auto payload = FFmpegBufferFactory::wrapFrame(std::move(frame.value()), kind, MediaRuntimeLineageAllocation{});
        if (!payload) return Step::failure(payload.error());
        payload.value()->setTimeDescriptor(time);
        auto* captured = dynamic_cast<FFmpegFrameBuffer*>(payload.value().get());
        if (!captured) return Step::failure(ErrorInfo::internalError("Capture output requires a frame buffer"));
        if (videoIngress) {
            if (auto status = captured->bindVideoIngress(*videoIngress); !status) return Step::failure(status.error());
        }
        if (m_generation) {
            if (auto status = captured->bindCaptureClock(*m_generation); !status) return Step::failure(status.error());
        }
        if (auto status = reservation.value().attachTo(*payload.value()); !status)
            return Step::failure(status.error());
        m_audioFirst = !audio;
        return processProgress(emitOutput(context, audio ? "audio" : "video", payload.value()));
    }
    const auto now = std::chrono::steady_clock::now();
    if (m_framePeriod.count() <= 0)
        return Step::failure(ErrorInfo::invalidArgument("capture poll period must be representable"));
    if (m_pollDeadline <= now) {
        const auto elapsedPeriods = (now - m_pollDeadline) / m_framePeriod;
        m_pollDeadline += m_framePeriod * (elapsedPeriods + 1);
    }
    return Step::success(MediaNodeProcessResult::waitingUntilInputOrDeadline(m_pollDeadline));
}

::media::Status CaptureInputNode::closeCapture()
{
    auto session = std::move(m_session);
    if (!session) return Status::success();
    auto stopped = session->stop();
    const auto& t = m_timing;
    if (t.frames) {
        const auto us = [](auto duration) {
            return std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(duration).count());
        };
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::Summary, MediaGraphDiagnosticPhase::RuntimeNode,
            "capture_retention frames=" + std::to_string(t.frames) +
            " successful_read_total_us=" + us(t.read) + " allocate_total_us=" + us(t.allocate) +
            " copy_total_us=" + us(t.copy) + " release_total_us=" + us(t.release) +
            " peak_lease_us=" + us(t.peakLease) + " leases_over_period=" + std::to_string(t.overPeriod) +
            " peak_between_leases_us=" + us(t.peakBetweenLeases));
    }
    return stopped ? Status::success() : Status::failure(stopped.error());
}

::media::Status CaptureInputNode::stop(MediaGraphExecutionContext& context)
{
    auto stopped = closeCapture();
    auto runtime = FFmpegNodeRuntime::stop(context);
    return stopped ? runtime : stopped;
}

void CaptureInputNode::abort(MediaGraphExecutionContext& context) noexcept
{
    try {
        if (auto status = closeCapture(); !status)
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::Summary, MediaGraphDiagnosticPhase::RuntimeLifecycle,
                "capture abort cleanup failed: " + status.error().describe());
    } catch (...) {
        // The local session owner unwinds even if diagnostic formatting fails.
    }
    FFmpegNodeRuntime::abort(context);
}

} // namespace media::ffmpeg::graph
