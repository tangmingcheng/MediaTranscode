#pragma once

#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"
#include "internal/graph/protocol/mpegts/MediaTsMaterializedStreamConfig.h"

namespace media::ffmpeg::graph {

class MediaCanonicalAccessUnitBuffer;

class MediaTsStartupPrefix {
public:
    virtual ~MediaTsStartupPrefix() = default;
    virtual ::media::Result<const MediaCanonicalAccessUnitBuffer*> next() = 0;
};

struct MediaTsEncodedStartupPlan final {
    MediaTsMuxPlan mux;
    MediaTsMaterializedVideoConfig videoConfig;
    MediaTsPrefixServicePlan service;
    std::uint64_t demandWireBytesPerSecond;
    MediaRunningTime preparedTransportLead;
    MediaRunningTime encodedReservationLead;

    ::media::Result<MediaRunningTime> selectTransportLead(
        MediaTsStartupPrefix& prefix) const;
};

} // namespace media::ffmpeg::graph
