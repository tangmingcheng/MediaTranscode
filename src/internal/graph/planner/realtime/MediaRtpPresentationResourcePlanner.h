#pragma once
#include "media_transcode/Result.h"

#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/model/MediaThreadingPolicy.h"

namespace media::ffmpeg::graph {
struct MediaRtpPresentationSource;

struct MediaRtpPresentationResources final {
    MediaGraphPayloadCreditPlan credits;
    std::size_t referenceBytes;
    MediaThreadingPolicy threading;
};

class MediaRtpPresentationResourcePlanner final {
public:
    static Result<MediaRtpPresentationResources> plan(const MediaGraph& graph,
        const MediaRtpPresentationSource& source, MediaNodeId packet, MediaNodeId decoder,
        MediaNodeId filter, std::uint64_t displayResidence);
};
} // namespace media::ffmpeg::graph
