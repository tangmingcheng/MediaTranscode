#pragma once

#include "MediaRtpDecoderPreparation.h"
#include "internal/graph/model/MediaRealtimeEdgePolicySet.h"
#include "MediaStandaloneRtpVideoSource.h"
#include "MediaPreparedRtpInputStoragePlanner.h"

namespace media::ffmpeg::graph {

// Sealed input and reset decoder are handed off together for a single replay.
struct MediaRtpPresentationSource final {
    MediaPreparedRealtimeInput ingress;
    MediaRealtimeRtpInputNodePlan input;
    MediaPreparedRtpInputStorageFacts storage;
    MediaRealtimeRawInputPlan raw;
    MediaVideoSourcePlan video;
    std::shared_ptr<MediaPreparedVideoDecoder> decoder;
    AVPixelFormat surfaceFormat;
    std::uint64_t decoderSurfaceBytes;
    MediaVideoSourceTiming timing;
    MediaGraphQueueParameters queues;
    MediaRealtimeEdgePolicySet edges;
    bool requireKeyFrame;

    static Result<MediaRtpPresentationSource> prepare(
        const MediaRealtimeRtpTranscodeRequest& request, MediaHardwareDeviceKind device,
        const MediaPreparationControl& control);
};

} // namespace media::ffmpeg::graph
