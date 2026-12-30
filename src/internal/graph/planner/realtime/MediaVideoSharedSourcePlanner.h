#pragma once
#include "internal/graph/planner/MediaPipelinePlanner.h"

namespace media::ffmpeg::graph {
class MediaVideoSharedSourcePlanner final {
public:
    static ::media::Result<MediaVideoSharedSourcePlan> plan(
        const MediaPipelinePlan& pipeline, const MediaInputVideoStreamInfo& source,
        MediaVideoFrameLineageProduct frameProduct);
};
} // namespace media::ffmpeg::graph
