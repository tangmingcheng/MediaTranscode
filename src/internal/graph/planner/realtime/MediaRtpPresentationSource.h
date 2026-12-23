#pragma once

#include "MediaRtpDecoderPreparation.h"
#include "MediaStandaloneRtpVideoSource.h"

namespace media::ffmpeg::graph {

// Sealed input and reset decoder are handed off together for a single replay.
struct MediaRtpPresentationSource final {
    MediaPreparedRtpSource ingress;
    MediaRealtimeRawInputPlan raw;
    MediaVideoSourcePlan video;
    std::shared_ptr<MediaPreparedVideoDecoder> decoder;
    AVPixelFormat surfaceFormat;

    static Result<MediaRtpPresentationSource> prepare(
        const MediaRealtimeRtpTranscodeRequest& request, MediaHardwareDeviceKind device,
        const MediaPreparationControl& control);
};

} // namespace media::ffmpeg::graph
