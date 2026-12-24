#include "internal/graph/planner/capability/MediaStreamCapabilityProbe.h"

#include "internal/graph/planner/capability/MediaAudioCapabilityProbe.h"
#include "internal/graph/planner/capability/MediaInputCapabilityProbe.h"
#include "internal/graph/planner/realtime/MediaPreparedGenericInputPlanner.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "internal/graph/utils/MediaCodecNameUtils.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
}

#include <string>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

std::string ffmpegErrorString(int errorCode)
{
    char text[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(errorCode, text, sizeof(text));
    return text;
}

MediaRational frameRate(const AVStream& stream) noexcept
{
    const AVRational value = stream.avg_frame_rate.num != 0 && stream.avg_frame_rate.den != 0
        ? stream.avg_frame_rate
        : stream.r_frame_rate;
    return MediaRational{ value.num, value.den };
}

::media::Result<MediaInputVideoStreamInfo> inspectVideoContext(AVFormatContext& context)
{
    const int streamIndex = av_find_best_stream(&context, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (streamIndex < 0) {
        return ::media::Result<MediaInputVideoStreamInfo>::failure(
            ::media::ErrorInfo::ffmpegFailure("av_find_best_stream(video): " + ffmpegErrorString(streamIndex), streamIndex));
    }
    const AVStream* stream = context.streams[streamIndex];
    const AVCodecParameters* parameters = stream ? stream->codecpar : nullptr;
    const char* codecName = parameters ? avcodec_get_name(parameters->codec_id) : nullptr;
    if (!codecName || std::string(codecName) == "unknown") {
        return ::media::Result<MediaInputVideoStreamInfo>::failure(
            ::media::ErrorInfo::unsupported("input video codec is unknown"));
    }

    MediaInputVideoStreamInfo info;
    info.streamIndex = streamIndex;
    info.codecName = canonicalCodecName(codecName);
    info.width = parameters->width;
    info.height = parameters->height;
    info.sampleAspectRatio = {parameters->sample_aspect_ratio.num, parameters->sample_aspect_ratio.den};
    info.bitrateBitsPerSecond = parameters->bit_rate;
    info.sourceColorRange = parameters->color_range;
    info.frameRate = frameRate(*stream);
    return ::media::Result<MediaInputVideoStreamInfo>::success(std::move(info));
}

::media::Result<::media::ffmpeg::InputFormatContextPtr> openAndInspect(
    const std::string& inputUrl, AVDictionary** inputOptions)
{
    auto opened = MediaInputCapabilityProbe::open(inputUrl, inputOptions);
    if (!opened) return opened;
    auto context = std::move(opened).value();
    const int result = avformat_find_stream_info(context.get(), nullptr);
    if (result < 0) {
        return ::media::Result<::media::ffmpeg::InputFormatContextPtr>::failure(
            ::media::ErrorInfo::ffmpegFailure("avformat_find_stream_info: " + ffmpegErrorString(result), result));
    }
    return ::media::Result<::media::ffmpeg::InputFormatContextPtr>::success(std::move(context));
}

::media::Status attachRequiredRealtimeAudio(
    AVFormatContext& context,
    MediaRealtimeInputStreamInfo& streams)
{
    auto audio = MediaAudioCapabilityProbe::inspect(context);
    if (!audio) return ::media::Status::failure(audio.error());
    if (!audio.value().present) {
        return ::media::Status::failure(
            ::media::ErrorInfo::notInitialized(
                "Realtime AudioVideo input requires an audio stream"));
    }
    streams.hasAudio = true;
    streams.audio = std::move(audio).value().stream;
    return ::media::Status::success();
}

} // namespace

::media::Result<MediaInputVideoStreamInfo> MediaStreamCapabilityProbe::inspectVideo(
    const std::string& inputUrl, AVDictionary** inputOptions)
{
    auto context = openAndInspect(inputUrl, inputOptions);
    if (!context) return ::media::Result<MediaInputVideoStreamInfo>::failure(context.error());
    return inspectVideoContext(*context.value());
}

::media::Result<MediaRealtimeInputStreamInfo> MediaStreamCapabilityProbe::inspectRealtime(
    const std::string& inputUrl, AVDictionary** inputOptions,
    MediaTranscodeStreamSet streamSet)
{
    auto context = openAndInspect(inputUrl, inputOptions);
    if (!context) return ::media::Result<MediaRealtimeInputStreamInfo>::failure(context.error());
    auto video = inspectVideoContext(*context.value());
    if (!video) return ::media::Result<MediaRealtimeInputStreamInfo>::failure(video.error());

    MediaRealtimeInputStreamInfo info;
    info.video = std::move(video).value();
    if (streamSet == MediaTranscodeStreamSet::AudioVideo) {
        if (auto audio = attachRequiredRealtimeAudio(*context.value(), info);
            !audio) {
            return ::media::Result<MediaRealtimeInputStreamInfo>::failure(
                audio.error());
        }
    }
    return ::media::Result<MediaRealtimeInputStreamInfo>::success(std::move(info));
}

::media::Result<MediaPreparedRealtimeInputScan> MediaStreamCapabilityProbe::prepareRealtime(
    const std::string& inputUrl, AVDictionary** inputOptions,
    MediaTranscodeStreamSet streamSet,
    const MediaRealtimeInputOpener& opener,
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaAvSyncStartupPolicy& startup)
{
    if (!opener) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            ::media::ErrorInfo::invalidArgument("prepareRealtime requires opener"));
    }
    auto opened = opener(inputUrl, inputOptions);
    if (!opened) return ::media::Result<MediaPreparedRealtimeInputScan>::failure(opened.error());
    auto input = std::move(opened).value();
    const int result = avformat_find_stream_info(input.get(), nullptr);
    if (result < 0) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            ::media::ErrorInfo::ffmpegFailure("avformat_find_stream_info: " + ffmpegErrorString(result), result));
    }

    auto video = inspectVideoContext(*input);
    if (!video) return ::media::Result<MediaPreparedRealtimeInputScan>::failure(video.error());
    MediaRealtimeInputStreamInfo streams;
    streams.video = std::move(video).value();
    if (streamSet == MediaTranscodeStreamSet::AudioVideo) {
        if (auto audio = attachRequiredRealtimeAudio(*input, streams);
            !audio) {
            return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
                audio.error());
        }
    }
    if (!streams.hasAudio) {
        // Keep the selected stream identical across preflight, replay and live demux.
        for (unsigned i = 0; i < input->nb_streams; ++i) {
            auto* stream = input->streams[i];
            if (stream->index != streams.video.streamIndex) stream->discard = AVDISCARD_ALL;
        }
        auto prepared = MediaPreparedRealtimeInput::create(std::move(input));
        if (!prepared) {
            return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
                prepared.error());
        }
        MediaPreparedRealtimeInputScan scan;
        scan.streams = std::move(streams);
        scan.prepared = std::move(prepared).value();
        return ::media::Result<MediaPreparedRealtimeInputScan>::success(
            std::move(scan));
    }
    const AVStream* videoStream = input->streams[streams.video.streamIndex];
    const AVStream* audioStream = input->streams[streams.audio.streamIndex];
    auto product = MediaPreparedGenericInputPlanner::plan(
        request, startup,
        streams.video.streamIndex,
        MediaRational{videoStream->time_base.num, videoStream->time_base.den},
        streams.audio.streamIndex,
        MediaRational{audioStream->time_base.num, audioStream->time_base.den});
    if (!product) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            product.error());
    }
    auto generic = MediaPreparedGenericInput::prepare(
        std::move(input), std::move(product).value(), startup);
    if (!generic) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            generic.error());
    }
    auto prepared = MediaPreparedRealtimeInput::create(
        std::move(generic).value());
    if (!prepared) return ::media::Result<MediaPreparedRealtimeInputScan>::failure(prepared.error());

    MediaPreparedRealtimeInputScan scan;
    scan.streams = std::move(streams);
    scan.prepared = std::move(prepared).value();
    return ::media::Result<MediaPreparedRealtimeInputScan>::success(std::move(scan));
}

} // namespace media::ffmpeg::graph
