#pragma once

#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/builder/MediaEncodedBranchEndpoints.h"
#include "internal/graph/model/MediaRealtimeEdgePolicySet.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/planner/MediaPipelinePlanner.h"
#include "media_transcode/Result.h"
#include "internal/graph/planner/video/MediaVideoOutputPlan.h"
#include "internal/graph/model/MediaVideoDecodeLineageProduct.h"
#include "internal/graph/model/MediaVideoSourceTiming.h"

#include <string>
#include <optional>

namespace media::ffmpeg::graph {

struct MediaSharedVideoDecodeEndpoints final {
    MediaEndpoint frame;
    MediaEndpoint codec;
};

struct MediaVideoBranchConnectionOptions {
    std::string prefix = "video.transcode";
    MediaGraphQueueParameters queues;
    MediaRealtimeEdgePolicySet edgePolicies;
    std::optional<MediaVideoLineageEdgePolicySet> lineageEdgePolicies;
    bool inputStartRequiresKeyFrame = false;
    std::optional<std::size_t> canonicalLineageCapacity;
    std::optional<bool> generationStartRequiresKeyFrame;

    MediaNodeId formatSourceNode = MediaNodeId::invalid();
    std::string formatSourcePort = "format";

    MediaNodeId packetSourceNode = MediaNodeId::invalid();
    std::string packetSourcePort = "video";

    std::optional<MediaSharedVideoDecodeEndpoints> sharedDecode;

};

struct MediaVideoTranscodeBranchOptions : MediaVideoBranchConnectionOptions {
    MediaPipelinePlan plan;
    MediaVideoTranscodeParameters parameters;
};

struct MediaVideoSourceBranchOptions : MediaVideoBranchConnectionOptions {
    MediaVideoSourcePlan plan;
    int sourceStreamIndex;
    MediaVideoSourceTiming timing;
    std::optional<MediaRational> maximumFrameDuplicationGap;
};

struct MediaVideoSourceDecoderEndpoints final {
    MediaEndpoint frame;
    MediaNodeId codecResolver;
    MediaProcessingNodeOwnership processing;
    MediaVideoBranchBindings bindings;
};

struct MediaVideoSourceFrameEndpoints final {
    MediaEndpoint frame;
    MediaNodeId preparationOwner;
    MediaProcessingNodeOwnership processing;
    MediaVideoBranchBindings bindings;
};

struct MediaVideoOutputEncoderOptions final {
    std::string prefix;
    MediaVideoOutputPlan plan;
    MediaRealtimeEdgePolicySet edgePolicies;
    std::size_t canonicalLineageCapacity;
    bool generationStartRequiresKeyFrame;
};

class MediaVideoTranscodeBranchBuilder final {
public:
    static ::media::Result<MediaNodeId> addSourceCopy(
        MediaGraph& graph, const std::string& prefix, const MediaVideoFilterExecutionPlan& plan);
    static ::media::Result<MediaEncodedBranchEndpoints> build(
        MediaGraph& graph,
        const MediaVideoTranscodeBranchOptions& options);

    static ::media::Result<MediaVideoSourceBranchEndpoints> buildSource(
        MediaGraph& graph, const MediaVideoSourceBranchOptions& options,
        MediaEndpoint outputEncoderCodec);
    static ::media::Result<MediaVideoSourceDecoderEndpoints> buildSourceDecoder(
        MediaGraph& graph, const MediaVideoSourceBranchOptions& options,
        std::optional<MediaVideoDecodeLineageProduct> product);
    static ::media::Result<MediaVideoSourceFrameEndpoints> buildSourceFrames(
        MediaGraph& graph, const MediaVideoSourceBranchOptions& options,
        MediaEndpoint sourceFrame, MediaEndpoint outputEncoderCodec,
        const MediaEdgePolicy& inputFramePolicy, MediaEndpoint releasedFrame);
    static ::media::Result<MediaOutputEncoderEndpoints> buildOutputEncoder(
        MediaGraph& graph, const MediaVideoOutputEncoderOptions& options);

private:
    MediaVideoTranscodeBranchBuilder() = default;
};

} // namespace media::ffmpeg::graph
