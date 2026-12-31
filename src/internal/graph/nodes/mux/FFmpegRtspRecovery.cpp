#include "internal/graph/nodes/mux/FFmpegRtspRecovery.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/runtime/ffmpeg/FFmpegOutputContextFactory.h"

#include <cerrno>
#include <string_view>
#include <utility>

namespace media::ffmpeg::graph {

FFmpegRtspRecovery::FFmpegRtspRecovery(RtspRecoveryOptions options)
    : m_options(std::move(options))
{
}

::media::Status FFmpegRtspRecovery::snapshot(const AVFormatContext& context)
{
    if (!context.url || !*context.url || !context.oformat ||
        std::string_view(context.oformat->name) != "rtsp" || !context.nb_streams)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "RTSP recovery requires an owned publication with registered streams"));
    m_url = context.url;
    m_tracks.reserve(context.nb_streams);
    for (unsigned i = 0; i < context.nb_streams; ++i) {
        const auto& stream = *context.streams[i];
        auto parameters = ::media::ffmpeg::makeCodecParameters();
        if (!parameters) return ::media::Status::failure(
            ::media::ErrorInfo::allocationFailed("RTSP stream snapshot"));
        const int ret = avcodec_parameters_copy(parameters.get(), stream.codecpar);
        if (ret < 0) return FFmpegGraphError::statusFromCode(ret, "RTSP stream snapshot");
        m_tracks.push_back({std::move(parameters), stream.time_base,
                            stream.avg_frame_rate, stream.r_frame_rate});
    }
    return ::media::Status::success();
}

::media::Result<::media::ffmpeg::OutputFormatContextPtr> FFmpegRtspRecovery::reopen() const
{
    using Result = ::media::Result<::media::ffmpeg::OutputFormatContextPtr>;
    auto output = FFmpegOutputContextFactory::open(m_url, "rtsp", m_options.transport);
    if (!output) return output;
    for (const auto& track : m_tracks) {
        auto* stream = avformat_new_stream(output.value().get(), nullptr);
        if (!stream) return Result::failure(::media::ErrorInfo::allocationFailed("RTSP stream"));
        const int ret = avcodec_parameters_copy(stream->codecpar, track.parameters.get());
        if (ret < 0) return Result::failure(FFmpegGraphError::fromCode(ret, "RTSP stream restore"));
        stream->time_base = track.timeBase;
        stream->avg_frame_rate = track.averageRate;
        stream->r_frame_rate = track.frameRate;
    }
    return output;
}

bool FFmpegRtspRecovery::retryable(int error) const noexcept
{
    return error == AVERROR(EPIPE) || error == AVERROR(ECONNRESET) ||
           error == AVERROR(ECONNREFUSED) || error == AVERROR(ECONNABORTED) ||
           error == AVERROR(ETIMEDOUT) || error == AVERROR(ENETUNREACH) ||
           error == AVERROR(EHOSTUNREACH) || error == AVERROR(ENOTCONN) ||
           error == AVERROR_EOF || error == AVERROR(EIO);
}

void FFmpegRtspRecovery::disconnected(const ::media::ErrorInfo& error)
{
    m_waiting = true;
    mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
        "rtsp_recovery state=waiting_for_key error=" + error.describe());
}

void FFmpegRtspRecovery::resumed()
{
    m_waiting = false;
    mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
        "rtsp_recovery state=resumed first_packet=video_key");
}

void FFmpegRtspRecovery::beginIo() noexcept
{
    m_started = std::chrono::steady_clock::now();
}

bool FFmpegRtspRecovery::expired() const noexcept
{
    return std::chrono::steady_clock::now() - m_started >= m_options.ioBudget;
}

} // namespace media::ffmpeg::graph
