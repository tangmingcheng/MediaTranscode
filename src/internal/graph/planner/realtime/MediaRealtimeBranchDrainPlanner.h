#pragma once

#include "internal/graph/core/MediaNodeId.h"
#include "internal/graph/model/MediaRuntimeBranchDrainPlan.h"
#include "media_transcode/Result.h"

#include <vector>

namespace media::ffmpeg::graph {

class MediaGraph;
struct MediaAvSyncRuntimeBinding;

struct MediaScheduledOutputDrainPlan final {
    MediaRuntimeBranchDrainPlan limits;
    MediaNodeId scheduler;
    std::vector<MediaNodeId> members;
};

class MediaRealtimeBranchDrainPlanner final {
public:
    static ::media::Result<MediaRuntimeBranchDrainPlan> plan(
        MediaRunningTime sessionProgressTimeout);

    static ::media::Result<MediaScheduledOutputDrainPlan> planScheduled(
        MediaRunningTime sessionProgressTimeout, const MediaGraph& graph,
        const MediaAvSyncRuntimeBinding& binding);

private:
    MediaRealtimeBranchDrainPlanner() = delete;
};

} // namespace media::ffmpeg::graph
