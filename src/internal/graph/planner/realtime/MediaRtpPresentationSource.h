#pragma once

#include "MediaRtpDecoderPreparation.h"
#include "MediaStandaloneRtpVideoSource.h"

namespace media::ffmpeg::graph {

// The ingress owner keeps receiving until the consumer seals it for graph replay.
struct MediaRtpPresentationSource final {
    MediaRtpSourcePreflight capture;
    MediaRealtimeRawInputPlan raw;
    MediaVideoSourcePlan video;
    std::unique_ptr<FFmpegFormatContextBuffer> descriptor;
    MediaRtpSourceFirstFrameEvidence evidence;

    static Result<MediaRtpPresentationSource> prepare(
        const MediaRealtimeRtpTranscodeRequest& request, MediaHardwareDeviceKind device,
        const MediaPreparationControl& control);
};

} // namespace media::ffmpeg::graph
