#include "internal/graph/planner/realtime/MediaRealtimeVideoParametersPlanner.h"

extern "C" {
#include <libavformat/avformat.h>
}
#include <utility>
namespace media::ffmpeg::graph {
constexpr int RealtimeNoBidirectionalFrames = 0;

::media::Result<MediaVideoTranscodeParameters> MediaRealtimeVideoParametersPlanner::plan(
    const MediaRealtimeVideoTranscodeParameters& requested,
    const MediaRealtimeOutputConfig& output)
{
    using Result = ::media::Result<MediaVideoTranscodeParameters>;
    if (!output.streamLayout || (*output.streamLayout != RealtimeOutputStreamLayout::SeparateStreams &&
        *output.streamLayout != RealtimeOutputStreamLayout::MuxedTransportStream))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Realtime encoder parameters require a supported explicit output layout"));
    MediaVideoTranscodeParameters planned;
    planned.codecName = requested.codecName;
    planned.profile = requested.profile;
    planned.width = requested.width;
    planned.height = requested.height;
    planned.frameRate = requested.frameRate;
    planned.rateControl = requested.rateControl;
    planned.bitrateKbps = requested.bitrateKbps;
    planned.minBitrateKbps = requested.minBitrateKbps;
    planned.maxBitrateKbps = requested.maxBitrateKbps;
    planned.gop = requested.gop;
    planned.bFrames = RealtimeNoBidirectionalFrames;
    if (output.transport == MediaOutputTransportKind::RtspPublish) {
        const auto* muxer = av_guess_format("rtsp", nullptr, nullptr);
        if (!muxer) return Result::failure(::media::ErrorInfo::unsupported(
            "The linked FFmpeg build does not provide the RTSP output muxer"));
        planned.globalHeader = (muxer->flags & AVFMT_GLOBALHEADER) != 0;
    } else if (*output.streamLayout == RealtimeOutputStreamLayout::MuxedTransportStream)
        planned.globalHeader = true;
    return Result::success(std::move(planned));
}

} // namespace media::ffmpeg::graph
