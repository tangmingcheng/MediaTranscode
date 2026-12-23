#pragma once

#include "internal/graph/builder/MediaEndpoint.h"
#include <optional>

#include "internal/graph/runtime/factory/MediaRealtimeExecutableGraph.h"
#include "internal/graph/planner/realtime/MediaPresentationPlanner.h"

namespace media::ffmpeg::graph {

struct MediaPacketPresentationSource;

struct MediaPresentationSourceNodes {
    MediaNodeId input;
    MediaNodeId packetProducer;
    MediaNodeId resolver;
    MediaNodeId decoder;
    MediaEndpoint frame;
};

struct MediaPresentationAttachment {
    MediaSharedPresentationPlan plan;
    std::unique_ptr<VideoPresentationNode> sink;
};

struct MediaPresentationGraph {
    MediaRealtimeExecutableGraph executable;
    std::unique_ptr<VideoPresentationNode> sink;
    MediaThreadingPolicy threading;
    std::vector<std::unique_ptr<MediaRuntimeNode>> sourceNodes;
};

class MediaPresentationGraphBuilder final {
public:
    static Result<MediaPresentationSourceNodes> appendPacketSource(
        MediaGraph& graph, const MediaPacketPresentationSource& source);
    static Result<std::unique_ptr<VideoPresentationNode>> append(
        MediaGraph& graph, const std::string& name, const MediaEndpoint& frame,
        const std::optional<MediaEndpoint>& format, MediaPresentationBranch branch);
    static Result<MediaPresentationGraph> build(MediaPacketPresentationSource source,
                                                MediaPresentationBranch display);
    static Result<MediaPresentationGraph> build(MediaPreparedRealtimeInput input,
                                                MediaPresentationPlan plan);
};
} // namespace media::ffmpeg::graph
