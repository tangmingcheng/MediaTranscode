#pragma once
#include "MediaPresentationSurface.h"
#include "internal/graph/model/MediaVideoDecodeLineageProduct.h"

#include "MediaRtpDecoderPreparation.h"
#include "internal/graph/model/MediaRealtimeEdgePolicySet.h"
#include "MediaStandaloneRtpVideoSource.h"
#include "MediaPreparedRtpInputStoragePlanner.h"

namespace media::ffmpeg::graph {

// Sealed input and reset decoder are handed off together for a single replay.
struct MediaPacketPresentationSource final {
    MediaPreparedRealtimeInput ingress;
    MediaRealtimeRtpInputNodePlan input;
    RealtimeInputType type;
    MediaInputVideoStreamInfo stream;
    MediaPreparedInputPayloadEnvelope payload;
    std::size_t acquiringPackets;
    std::optional<MediaPreparedRtpStorageReservation> rtpReservation;
    MediaVideoSourcePlan video;
    std::optional<MediaVideoDecodeLineageProduct> decoderProduct;
    std::shared_ptr<MediaPreparedVideoDecoder> decoder;
    MediaPresentationSurface surface;
    std::uint64_t decoderSurfaceBytes;
    MediaVideoSourceTiming timing;
    MediaGraphQueueParameters queues;
    MediaRealtimeEdgePolicySet edges;
    bool requireKeyFrame;

    static Result<MediaPacketPresentationSource> prepare(
        const MediaRealtimeRtpTranscodeRequest& request, std::stop_token cancellation);
};

} // namespace media::ffmpeg::graph
