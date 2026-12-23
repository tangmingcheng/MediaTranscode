#pragma once

#include "MediaRtpSourcePreflight.h"
#include "internal/graph/planner/MediaPipelinePlanner.h"
#include "internal/graph/runtime/resource/MediaPreparationControl.h"

namespace media::ffmpeg::graph {

// Keep the probe alive while downstream consumers plan from the same observation.
struct MediaStandaloneRtpVideoSource final {
    MediaRtpSourcePreflight capture;
    MediaInputVideoStreamInfo video;
    std::optional<MediaDetectedRtpVideoSignaling> detected;

    static Result<MediaStandaloneRtpVideoSource> begin(
        const MediaRealtimeInputConfig& input, MediaTranscodeStreamSet streams,
        const MediaPreparationControl& control);
};

} // namespace media::ffmpeg::graph
