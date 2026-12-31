#pragma once

#include "internal/graph/builder/segments/MediaVideoTranscodeBranchNodes.h"
#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/planner/MediaPipelinePlanner.h"
#include "media_transcode/Result.h"
#include "internal/graph/model/MediaVideoFilterExecutionPlan.h"

namespace media::ffmpeg::graph {

class MediaVideoPlanOptionApplier final {
public:
    static ::media::Result<void> applySelectedPlan(MediaGraph& graph,
                                                   const MediaVideoTranscodeBranchNodes& nodes,
                                                   const MediaPipelinePlan& plan);

    static ::media::Result<void> applyEncoderPlan(
        MediaGraph& graph, const MediaVideoTranscodeBranchNodes& nodes,
        const MediaPipelineStagePlan& encoder, MediaVideoEncoderAbortPolicy abortPolicy);

    static ::media::Result<void> applySourceDecoderPlan(
        MediaGraph& graph, const MediaVideoTranscodeBranchNodes& nodes,
        const MediaVideoSourcePlan& plan, int sourceStreamIndex);

    static ::media::Result<void> applySourceFramePlan(
        MediaGraph& graph, const MediaVideoTranscodeBranchNodes& nodes,
        const MediaVideoSourcePlan& plan, MediaVideoSourceTiming timing,
        const std::optional<MediaRational>& maximumDuplicationGap);

    static ::media::Result<void> applyReadiness(
        MediaGraph& graph, MediaNodeId node, const MediaVideoFrameProducerFacts& facts);

    static ::media::Result<void> applySourceCopyFacts(
        MediaGraph& graph, MediaNodeId node, const std::optional<MediaHardwareDescriptor>& input,
        const std::optional<MediaHardwareDescriptor>& output, const MediaVideoFilterExecutionPlan& copy,
        MediaVideoFilterImplementation implementation);

    static ::media::Result<void> applyFilterExecutionPlan(
        MediaGraph& graph, MediaNodeId node, const MediaVideoFilterExecutionPlan& plan);

private:
    MediaVideoPlanOptionApplier() = default;
};

} // namespace media::ffmpeg::graph
