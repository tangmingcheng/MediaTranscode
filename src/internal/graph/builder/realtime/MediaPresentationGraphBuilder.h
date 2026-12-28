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

using MediaPresentationSinks = std::vector<std::unique_ptr<VideoPresentationNode>>;

struct MediaPresentationAttachment {
    MediaSharedPresentationPlan plan;
    MediaPresentationSinks sinks;
};

struct MediaPresentationGraph {
    MediaRealtimeExecutableGraph executable;
    MediaPresentationSinks sinks;
    MediaThreadingPolicy threading;
    std::vector<std::unique_ptr<MediaRuntimeNode>> sourceNodes;
};

class MediaPresentationGraphBuilder final {
public:
    static Result<MediaPresentationSourceNodes> appendPacketSource(
        MediaGraph& graph, const MediaPacketPresentationSource& source);
    static Result<MediaPresentationSinks> append(
        MediaGraph& graph, const MediaEndpoint& frame,
        const std::optional<MediaEndpoint>& format, MediaPresentationBranches branches);
    static Result<MediaPresentationGraph> build(MediaPacketPresentationSource source,
                                                MediaPresentationBranches display);
    static Result<MediaPresentationGraph> build(MediaPreparedRealtimeInput input,
                                                MediaPresentationPlan plan);
};
} // namespace media::ffmpeg::graph
