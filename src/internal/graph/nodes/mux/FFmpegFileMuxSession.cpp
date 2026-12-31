#include "internal/graph/nodes/mux/FFmpegFileMuxSession.h"

#include "internal/graph/runtime/buffer/FFmpegCodecContextBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegCodecParametersBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegFormatContextBuffer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketView.h"
#include "internal/graph/sync/MediaScheduledAccessUnit.h"

extern "C" {
#include <libavcodec/codec_par.h>
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
}

#include <string>
#include <string_view>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

::media::Status muxFailure(const AVOutputFormat& format, int code,
                           const char* operation, const char* phase)
{
    std::string detail(operation);
    detail += " (";
    detail += format.name;
    detail += ", ";
    detail += phase;
    detail += ')';
    return FFmpegGraphError::statusFromCode(code, std::move(detail));
}

AVRational toAVRational(MediaRational value) noexcept
{
    return AVRational{value.num, value.den};
}

bool known(AVRational value) noexcept
{
    return value.num != 0 && value.den != 0;
}

int streamIndexFor(MediaStreamKind kind, int videoIndex, int audioIndex) noexcept
{
    switch (kind) {
    case MediaStreamKind::Video: return videoIndex;
    case MediaStreamKind::Audio: return audioIndex;
    default: return invalidMediaStreamIndex;
    }
}

::media::Status setStreamIndex(MediaStreamKind kind,
                               int index,
                               int& videoIndex,
                               int& audioIndex)
{
    switch (kind) {
    case MediaStreamKind::Video:
        videoIndex = index;
        return ::media::Status::success();
    case MediaStreamKind::Audio:
        audioIndex = index;
        return ::media::Status::success();
    default:
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession stream config must be video or audio"));
    }
}

AVRational packetTimeBase(const MediaBufferRef& buffer) noexcept
{
    if (!buffer) return AVRational{0, 1};
    if (buffer->timeDescriptor().timeBase.isKnown()) {
        return toAVRational(buffer->timeDescriptor().timeBase);
    }
    if (buffer->formatDescriptor().time.timeBase.isKnown()) {
        return toAVRational(buffer->formatDescriptor().time.timeBase);
    }
    return AVRational{0, 1};
}

} // namespace

FFmpegFileMuxSession::FFmpegFileMuxSession(bool expectVideo, bool expectAudio,
                                           std::optional<RtspRecoveryOptions> recovery) noexcept
    : m_expectVideo(expectVideo)
    , m_expectAudio(expectAudio)
{
    if (recovery) m_recovery.emplace(std::move(*recovery));
}

FFmpegFileMuxSession::~FFmpegFileMuxSession()
{
    abort();
}

::media::Status FFmpegFileMuxSession::bindResource(MediaGraphExecutionContext&,
                                                    const MediaBufferRef& buffer)
{
    if (m_terminalFailure) return terminalStatus();
    if (m_finished) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession cannot bind resource after finish")));
    }
    if (m_outputContext) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession received duplicate output resource")));
    }
    auto* contextBuffer = dynamic_cast<FFmpegFormatContextBuffer*>(buffer.get());
    if (!contextBuffer || !contextBuffer->context()) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession requires output format context")));
    }
    if (contextBuffer->ownership() == FFmpegFormatContextOwnership::Output) {
        m_outputContextOwner = contextBuffer->takeOutputContext();
        m_outputContext = m_outputContextOwner.get();
    } else {
        m_outputContext = contextBuffer->context();
    }
    if (!m_outputContext) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::notInitialized(
                "FFmpegFileMuxSession output context transfer failed")));
    }
    auto configs = registerPendingStreamConfigs();
    return configs ? writeHeaderIfReady() : configs;
}

::media::Status FFmpegFileMuxSession::bindStreamConfig(MediaGraphExecutionContext&,
                                                        const MediaBufferRef& buffer)
{
    if (m_terminalFailure) return terminalStatus();
    if (m_finished || m_headerWritten) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession received late stream config")));
    }
    if (!dynamic_cast<FFmpegCodecContextBuffer*>(buffer.get()) &&
        !dynamic_cast<FFmpegCodecParametersBuffer*>(buffer.get())) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession expected stream config")));
    }
    auto planned = validatePlannedStream(buffer->streamKind());
    if (!planned) return preserve(planned);
    if (!m_outputContext) {
        m_pendingStreamConfigs.push_back(buffer);
        return ::media::Status::success();
    }
    auto registered = registerStreamFromConfig(buffer);
    return registered ? writeHeaderIfReady() : registered;
}

::media::Status FFmpegFileMuxSession::write(MediaGraphExecutionContext&,
                                             const MediaBufferRef& buffer)
{
    if (m_terminalFailure) return terminalStatus();
    if (m_finished) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession cannot write after finish")));
    }
    if (!FFmpegPacketView::muxPacket(buffer)) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession requires packet input")));
    }
    const bool restarting = m_recovery && m_recovery->waiting();
    if (restarting) {
        const auto* packet = FFmpegPacketView::muxPacket(buffer);
        if (buffer->streamKind() != MediaStreamKind::Video || !(packet->flags & AV_PKT_FLAG_KEY))
            return ::media::Status::success();
        if (interrupted()) return ::media::Status::success();
        auto output = m_recovery->reopen();
        if (!output) return preserve(::media::Status::failure(output.error()));
        m_outputContextOwner = std::move(output).value();
        m_outputContext = m_outputContextOwner.get();
        m_trailerAttempted = false;
        auto header = writeHeaderIfReady();
        if (!header) return handleDeliveryError(std::move(header));
    }
    if (!m_headerWritten) {
        return preserve(::media::Status::failure(::media::ErrorInfo::notInitialized(
            "FFmpeg mux packet arrived before resource and stream bindings completed")));
    }
    auto written = writePacketNow(buffer);
    if (!written) return handleDeliveryError(std::move(written));
    if (restarting) m_recovery->resumed();
    return written;
}

::media::Status FFmpegFileMuxSession::handleDeliveryError(::media::Status status)
{
    if (!m_recovery || interrupted() || !m_recovery->retryable(status.error().nativeCode))
        return preserve(std::move(status));
    m_recovery->disconnected(status.error());
    release();
    m_headerWritten = false;
    return ::media::Status::success();
}

::media::Result<MediaMuxSessionPollResult> FFmpegFileMuxSession::poll(
    MediaGraphExecutionContext&, const MediaChannel*)
{
    if (m_terminalFailure) {
        return ::media::Result<MediaMuxSessionPollResult>::failure(*m_terminalFailure);
    }
    return ::media::Result<MediaMuxSessionPollResult>::success({false, std::nullopt});
}

bool FFmpegFileMuxSession::hasPendingOutput() const noexcept
{
    return false;
}

bool FFmpegFileMuxSession::bindingsReady() const noexcept
{
    return m_headerWritten && !m_terminalFailure;
}

::media::Status FFmpegFileMuxSession::flush(MediaGraphExecutionContext&)
{
    if (m_terminalFailure) return terminalStatus();
    return writeHeaderIfReady();
}

::media::Status FFmpegFileMuxSession::finish(MediaGraphExecutionContext&,
    MediaMuxCompletionIntent intent)
{
    if (m_terminalFailure) return terminalStatus();
    if (m_recovery && m_recovery->waiting() && !m_outputContext) {
        m_finished = true;
        return ::media::Status::success();
    }
    if (m_preparationCancelled) return intent == MediaMuxCompletionIntent::RequestedStop
        ? ::media::Status::success()
        : preserve(::media::Status::failure(::media::ErrorInfo::notInitialized(
            "FFmpeg mux EOF cannot finish cancelled preparation")));
    if (m_finished) return ::media::Status::success();
    if (intent == MediaMuxCompletionIntent::RequestedStop && !m_headerWritten) {
        // Close only the IO this session owns, and retain a real close failure.
        // avio_closep clears pb, so the RAII deleter cannot close it twice.
        int closed = 0;
        if (m_outputContextOwner && m_outputContextOwner->oformat &&
            !(m_outputContextOwner->oformat->flags & AVFMT_NOFILE) && m_outputContextOwner->pb)
            closed = avio_closep(&m_outputContextOwner->pb);
        release();
        m_preparationCancelled = true;
        m_finished = true;
        if (closed < 0) return preserve(FFmpegGraphError::statusFromCode(
            closed, "avio_closep(cancel mux preparation)"));
        return ::media::Status::success();
    }
    if (!m_outputContext) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::notInitialized(
                "FFmpegFileMuxSession cannot finish without output resource")));
    }
    auto configs = registerPendingStreamConfigs();
    if (!configs) return configs;
    auto header = writeHeaderIfReady();
    if (!header) return header;
    if (!m_headerWritten) {
        return preserve(::media::Status::failure(
            ::media::ErrorInfo::notInitialized(
                "FFmpegFileMuxSession cannot finish before expected streams are registered")));
    }
    auto trailer = writeTrailerIfNeeded();
    if (!trailer) return trailer;
    m_finished = true;
    return ::media::Status::success();
}

void FFmpegFileMuxSession::abort() noexcept
{
    release();
    m_finished = true;
}

::media::Status FFmpegFileMuxSession::validatePlannedStream(MediaStreamKind kind) const
{
    switch (kind) {
    case MediaStreamKind::Video:
        if (m_expectVideo) return ::media::Status::success();
        break;
    case MediaStreamKind::Audio:
        if (m_expectAudio) return ::media::Status::success();
        break;
    default:
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession stream config must be video or audio"));
    }
    return ::media::Status::failure(
        ::media::ErrorInfo::invalidArgument(
            "FFmpegFileMuxSession received stream config excluded by the mux plan"));
}

::media::Status FFmpegFileMuxSession::registerPendingStreamConfigs()
{
    if (!m_outputContext || m_pendingStreamConfigs.empty()) {
        return ::media::Status::success();
    }
    auto pending = std::move(m_pendingStreamConfigs);
    m_pendingStreamConfigs.clear();
    for (const auto& buffer : pending) {
        auto status = registerStreamFromConfig(buffer);
        if (!status) return status;
    }
    return ::media::Status::success();
}

::media::Status FFmpegFileMuxSession::registerStreamFromConfig(const MediaBufferRef& buffer)
{
    if (!m_outputContext) {
        m_pendingStreamConfigs.push_back(buffer);
        return ::media::Status::success();
    }
    if (dynamic_cast<FFmpegCodecContextBuffer*>(buffer.get())) {
        return preserve(registerStreamFromCodecContext(buffer));
    }
    if (dynamic_cast<FFmpegCodecParametersBuffer*>(buffer.get())) {
        return preserve(registerStreamFromCodecParameters(buffer));
    }
    return preserve(::media::Status::failure(
        ::media::ErrorInfo::invalidArgument(
            "FFmpegFileMuxSession expected stream config")));
}

::media::Status FFmpegFileMuxSession::registerStreamFromCodecContext(
    const MediaBufferRef& buffer)
{
    auto* codecBuffer = dynamic_cast<FFmpegCodecContextBuffer*>(buffer.get());
    AVCodecContext* codec = codecBuffer ? codecBuffer->context() : nullptr;
    if (!codec || !known(codec->time_base)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession requires codec context and time_base"));
    }
    const MediaStreamKind kind = buffer->streamKind();
    if (kind != MediaStreamKind::Video && kind != MediaStreamKind::Audio) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession codec context must be video or audio"));
    }
    if (streamIndexFor(kind, m_videoStreamIndex, m_audioStreamIndex) != invalidMediaStreamIndex) {
        return ::media::Status::success();
    }
    AVStream* stream = avformat_new_stream(m_outputContext, nullptr);
    if (!stream) {
        return ::media::Status::failure(
            ::media::ErrorInfo::allocationFailed("avformat_new_stream"));
    }
    const int ret = avcodec_parameters_from_context(stream->codecpar, codec);
    if (ret < 0) return FFmpegGraphError::statusFromCode(ret, "avcodec_parameters_from_context");
    stream->codecpar->codec_tag = 0;
    stream->time_base = codec->time_base;
    if (kind == MediaStreamKind::Video) {
        stream->avg_frame_rate = codec->framerate;
        stream->r_frame_rate = codec->framerate;
    }
    return setStreamIndex(kind, stream->index, m_videoStreamIndex, m_audioStreamIndex);
}

::media::Status FFmpegFileMuxSession::registerStreamFromCodecParameters(
    const MediaBufferRef& buffer)
{
    auto* paramsBuffer = dynamic_cast<FFmpegCodecParametersBuffer*>(buffer.get());
    const AVCodecParameters* params = paramsBuffer ? paramsBuffer->parameters() : nullptr;
    if (!params || !buffer->timeDescriptor().timeBase.isKnown()) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession requires codec parameters and time_base"));
    }
    const MediaStreamKind kind = buffer->streamKind();
    if (kind != MediaStreamKind::Video && kind != MediaStreamKind::Audio) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession codec parameters must be video or audio"));
    }
    if (streamIndexFor(kind, m_videoStreamIndex, m_audioStreamIndex) != invalidMediaStreamIndex) {
        return ::media::Status::success();
    }
    AVStream* stream = avformat_new_stream(m_outputContext, nullptr);
    if (!stream) {
        return ::media::Status::failure(
            ::media::ErrorInfo::allocationFailed("avformat_new_stream"));
    }
    const int ret = avcodec_parameters_copy(stream->codecpar, params);
    if (ret < 0) return FFmpegGraphError::statusFromCode(ret, "avcodec_parameters_copy");
    stream->codecpar->codec_tag = 0;
    stream->time_base = toAVRational(buffer->timeDescriptor().timeBase);
    return setStreamIndex(kind, stream->index, m_videoStreamIndex, m_audioStreamIndex);
}

::media::Status FFmpegFileMuxSession::writeHeaderIfReady()
{
    if (m_headerWritten) return ::media::Status::success();
    if (!m_outputContext || m_outputContext->nb_streams == 0 || !expectedStreamsRegistered()) {
        return ::media::Status::success();
    }
    if (m_outputContextOwner && std::string_view(m_outputContext->oformat->name) == "rtsp") {
        if (m_recovery && !m_recovery->waiting()) {
            auto snapshot = m_recovery->snapshot(*m_outputContext);
            if (!snapshot) return preserve(std::move(snapshot));
        }
        m_ioExpired = false;
        if (m_recovery) m_recovery->beginIo();
        m_outputContext->interrupt_callback = AVIOInterruptCB{
            [](void* opaque) noexcept -> int {
                auto& session = *static_cast<FFmpegFileMuxSession*>(opaque);
                if (!session.interrupted()) {
                    if (session.m_recovery && (session.m_headerWritten || session.m_recovery->waiting()) &&
                        session.m_recovery->expired()) {
                        session.m_ioExpired = true;
                        return 1;
                    }
                    return 0;
                }
                session.m_ioInterrupted.store(true);
                return 1;
            }, this};
    }
    const int ret = avformat_write_header(m_outputContext, nullptr);
    // RTSP can translate an interrupted OPTIONS read to AVERROR_INVALIDDATA.
    if (ret < 0 && m_ioInterrupted.load())
        return preserve(::media::Status::failure(::media::ErrorInfo::make(
            ::media::ErrorCode::Cancelled, "RTSP session setup interrupted", ret)));
    if (ret < 0) {
        auto failure = muxFailure(*m_outputContext->oformat, m_ioExpired ? AVERROR(ETIMEDOUT) : ret,
                                  "avformat_write_header", "session setup");
        if (m_recovery && m_recovery->waiting()) return failure;
        return preserve(std::move(failure));
    }
    m_headerWritten = true;
    return ::media::Status::success();
}

::media::Status FFmpegFileMuxSession::writePacketNow(const MediaBufferRef& buffer)
{
    const auto* scheduled = dynamic_cast<const MediaScheduledAccessUnit*>(buffer.get());
    const AVPacket* source = FFmpegPacketView::muxPacket(buffer);
    if (!m_outputContext || !source) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession requires output context and packet"));
    }
    const int targetIndex = streamIndexFor(
        buffer->streamKind(), m_videoStreamIndex, m_audioStreamIndex);
    if (targetIndex == invalidMediaStreamIndex ||
        targetIndex >= static_cast<int>(m_outputContext->nb_streams)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession packet stream is not registered"));
    }
    AVStream* muxStream = m_outputContext->streams[targetIndex];
    const AVRational sourceTimeBase = scheduled ? AVRational{1, 1000000000} : packetTimeBase(buffer);
    const AVRational muxTimeBase = muxStream ? muxStream->time_base : AVRational{0, 1};
    if (!known(sourceTimeBase) || !known(muxTimeBase)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpegFileMuxSession requires packet time_base"));
    }
    auto packet = ::media::ffmpeg::makePacket();
    if (!packet) {
        return ::media::Status::failure(
            ::media::ErrorInfo::allocationFailed("av_packet_alloc"));
    }
    const int refRet = av_packet_ref(packet.get(), source);
    if (refRet < 0) return FFmpegGraphError::statusFromCode(refRet, "av_packet_ref");
    if (scheduled) {
        packet->pts = scheduled->presentationOnMaster().nanoseconds();
        packet->dts = scheduled->dispatchOnMaster().nanoseconds();
        packet->duration = scheduled->canonicalDuration().nanoseconds();
    }
    av_packet_rescale_ts(packet.get(), sourceTimeBase, muxTimeBase);
    packet->stream_index = targetIndex;
    m_ioInterrupted.store(false);
    m_ioExpired = false;
    if (m_recovery) m_recovery->beginIo();
    const int writeRet = av_interleaved_write_frame(m_outputContext, packet.get());
    if (writeRet < 0 && m_ioInterrupted.load())
        return ::media::Status::failure(::media::ErrorInfo::make(
            ::media::ErrorCode::Cancelled, "RTSP media delivery interrupted", writeRet));
    return writeRet < 0
        ? muxFailure(*m_outputContext->oformat, m_ioExpired ? AVERROR(ETIMEDOUT) : writeRet, "av_interleaved_write_frame", "media delivery")
        : ::media::Status::success();
}

::media::Status FFmpegFileMuxSession::writeTrailerIfNeeded()
{
    const int ret = finalizeMuxer();
    if (ret < 0) return preserve(muxFailure(*m_outputContext->oformat, ret, "av_write_trailer", "session completion"));
    return ::media::Status::success();
}

int FFmpegFileMuxSession::finalizeMuxer() noexcept
{
    if (!m_outputContext || !m_headerWritten || m_trailerAttempted) return 0;
    // Even a failed trailer consumes the muxer's private state.
    m_trailerAttempted = true;
    if (m_recovery) m_recovery->beginIo();
    return av_write_trailer(m_outputContext);
}

::media::Status FFmpegFileMuxSession::preserve(::media::Status status)
{
    if (!status && !m_terminalFailure) m_terminalFailure = status.error();
    return m_terminalFailure ? terminalStatus() : status;
}

::media::Status FFmpegFileMuxSession::terminalStatus() const
{
    return ::media::Status::failure(*m_terminalFailure);
}

bool FFmpegFileMuxSession::expectedStreamsRegistered() const noexcept
{
    return (!m_expectVideo || m_videoStreamIndex != invalidMediaStreamIndex) &&
           (!m_expectAudio || m_audioStreamIndex != invalidMediaStreamIndex);
}

void FFmpegFileMuxSession::release() noexcept
{
    // RTSP owns its sockets outside AVIOContext. Only its trailer closes
    // the transport and nested RTP muxers after a successful header.
    // Cleanup must not replace the error that caused the abort.
    if (m_outputContextOwner && m_outputContextOwner->oformat &&
        std::string_view(m_outputContextOwner->oformat->name) == "rtsp")
        finalizeMuxer();
    m_pendingStreamConfigs.clear();
    m_outputContext = nullptr;
    m_outputContextOwner.reset();
}

} // namespace media::ffmpeg::graph
