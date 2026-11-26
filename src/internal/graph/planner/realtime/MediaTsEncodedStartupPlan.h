#pragma once

#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"
#include "internal/graph/protocol/mpegts/MediaTsMaterializedStreamConfig.h"

namespace media::ffmpeg::graph {

class MediaCanonicalAccessUnitBuffer;

struct MediaTsEncodedStartupPlan final {
    MediaTsMuxPlan mux;
    MediaTsMaterializedVideoConfig videoConfig;
    MediaTsPrefixServicePlan service;

    ::media::Result<MediaRunningTime> minimumWindow(
        const MediaCanonicalAccessUnitBuffer& video, MediaRunningTime videoDispatch,
        const MediaCanonicalAccessUnitBuffer& audio, MediaRunningTime audioDispatch) const;
};

} // namespace media::ffmpeg::graph
