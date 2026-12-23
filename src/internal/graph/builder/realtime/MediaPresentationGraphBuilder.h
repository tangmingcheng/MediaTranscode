#pragma once

#include "internal/graph/builder/MediaEndpoint.h"
#include <optional>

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
    static Result<std::unique_ptr<VideoPresentationNode>> append(
        MediaGraph& graph, const std::string& name, const MediaEndpoint& frame,
        const std::optional<MediaEndpoint>& format, MediaPresentationBranch branch);
    static Result<MediaPresentationGraph> build(MediaPreparedRealtimeInput input,
                                                MediaPresentationPlan plan);
};
} // namespace media::ffmpeg::graph
