#pragma once
#include "media_transcode/Result.h"

#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/model/MediaThreadingPolicy.h"

namespace media::ffmpeg::graph {
struct MediaPacketPresentationSource;

struct MediaPacketPresentationResources final {
    MediaGraphPayloadCreditPlan credits;
    std::size_t referenceBytes;
    MediaThreadingPolicy threading;
};

class MediaPacketPresentationResourcePlanner final {
public:
    static Result<MediaPacketPresentationResources> plan(const MediaGraph& graph,
        const MediaPacketPresentationSource& source, MediaNodeId packet, MediaNodeId decoder,
        MediaNodeId frameProducer, std::uint64_t displayResidence);
};
} // namespace media::ffmpeg::graph
