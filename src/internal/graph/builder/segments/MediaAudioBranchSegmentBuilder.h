#pragma once

#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/model/MediaRealtimeEdgePolicySet.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/planner/MediaAudioPipelinePlanner.h"
#include "internal/graph/sync/MediaAudioCorrection.h"
#include "internal/graph/sync/MediaAvSyncGroupKey.h"
#include "internal/graph/builder/MediaEncodedBranchEndpoints.h"
#include "internal/graph/sync/lineage/MediaAudioLineageExecutionMode.h"
#include "media_transcode/Result.h"
#include "internal/graph/planner/audio/MediaAudioEncoderFifoRetentionPlan.h"

#include <cstddef>
#include <optional>
#include <string>

namespace media::ffmpeg::graph {

struct MediaAudioBranchSegmentOptions {
    std::string prefix = "audio";
    MediaAudioPipelinePlan plan;
    MediaGraphQueueParameters queues;
    MediaRealtimeEdgePolicySet edgePolicies;

    MediaNodeId formatSourceNode = MediaNodeId::invalid();
    std::string formatSourcePort = "format";

    MediaEndpoint frameSource;
    MediaNodeId packetSourceNode = MediaNodeId::invalid();
    std::string packetSourcePort = "audio";

    std::optional<bool> normalizeInputPackets;
    std::optional<MediaAudioCorrectionExecutionMode> correctionMode;
    std::optional<MediaAudioLineageExecutionMode> lineageMode;
    std::optional<std::size_t> lineageCapacity;
    std::optional<MediaAudioEncoderFifoRetentionPlan> encoderFifoRetention;
    std::optional<std::uint64_t> correctionGeneration;
    std::optional<std::size_t> correctionLookaheadWindows;
    std::optional<int> maximumResamplerOutputBlockSamples;
    std::optional<MediaAvSyncGroupKey> syncGroup;
};

class MediaAudioBranchSegmentBuilder final {
public:
    static ::media::Result<MediaEncodedBranchEndpoints> build(
        MediaGraph& graph,
        const MediaAudioBranchSegmentOptions& options);

private:
    MediaAudioBranchSegmentBuilder() = default;
};

} // namespace media::ffmpeg::graph
