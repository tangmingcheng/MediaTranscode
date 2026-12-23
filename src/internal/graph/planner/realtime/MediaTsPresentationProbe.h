#pragma once

#include "MediaRealtimeInputPlanner.h"
#include "internal/graph/runtime/resource/MediaPreparationControl.h"
#include "MediaPresentationVideoPlanner.h"
#include "internal/graph/runtime/buffer/MediaPreparedVideoDecoder.h"

namespace media::ffmpeg::graph {

struct MediaTsPresentationProbe final {
    MediaPreparedRealtimeInputScan input;
    MediaVideoSourcePlan video;
    MediaVideoSourceTiming timing;
    std::shared_ptr<MediaPreparedVideoDecoder> decoder;
    AVPixelFormat surfaceFormat;
    std::uint64_t decoderSurfaceBytes;
    std::size_t maximumPacketBytes;

    static Result<MediaTsPresentationProbe> prepare(
        const MediaRealtimeRtpTranscodeRequest& request, const MediaPreparationControl& control);
};

} // namespace media::ffmpeg::graph
