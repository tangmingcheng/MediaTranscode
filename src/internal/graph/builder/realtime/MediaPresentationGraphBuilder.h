#pragma once

#include "internal/graph/runtime/factory/MediaRealtimeExecutableGraph.h"
#include "internal/graph/planner/realtime/MediaPresentationPlanner.h"

namespace media::ffmpeg::graph {

struct MediaPresentationGraph {
    MediaRealtimeExecutableGraph executable;
    std::unique_ptr<VideoPresentationNode> sink;
    MediaThreadingPolicy threading;
};

class MediaPresentationGraphBuilder final {
public:
    static Result<MediaPresentationGraph> build(MediaPreparedRealtimeInput input,
                                                MediaPresentationPlan plan);
};
} // namespace media::ffmpeg::graph
