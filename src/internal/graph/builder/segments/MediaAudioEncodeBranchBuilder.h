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
#include <string>
#include <optional>

namespace media::ffmpeg::graph {

struct MediaAudioEncodeBranchOptions {
    std::string prefix = "audio.encode";
    MediaAudioPipelinePlan plan;
    MediaGraphQueueParameters queues;
    MediaRealtimeEdgePolicySet edgePolicies;

    MediaNodeId formatSourceNode = MediaNodeId::invalid();
    std::string formatSourcePort = "format";

    MediaEndpoint frameSource;
    MediaNodeId packetSourceNode = MediaNodeId::invalid();
    std::string packetSourcePort = "audio";

    std::optional<bool> normalizePackets;
    std::optional<MediaAudioCorrectionExecutionMode> correctionMode;
    std::optional<MediaAudioLineageExecutionMode> lineageMode;
    std::optional<std::size_t> lineageCapacity;
    std::optional<MediaAudioEncoderFifoRetentionPlan> encoderFifoRetention;
    std::optional<std::uint64_t> correctionGeneration;
    std::optional<std::size_t> correctionLookaheadWindows;
    std::optional<int> maximumResamplerOutputBlockSamples;
    std::optional<MediaAvSyncGroupKey> syncGroup;
};

struct MediaAudioOutputEncoderOptions final {
    std::string prefix;
    MediaResolvedAudioOutputPlan plan;
    MediaRealtimeEdgePolicySet edgePolicies;
    MediaAudioLineageExecutionMode lineageMode;
    std::optional<std::size_t> lineageCapacity;
    std::optional<MediaAudioEncoderFifoRetentionPlan> encoderFifoRetention;
    std::optional<MediaAvSyncGroupKey> syncGroup;
};

class MediaAudioEncodeBranchBuilder final {
public:
    static ::media::Result<MediaEncodedBranchEndpoints> build(
        MediaGraph& graph,
        const MediaAudioEncodeBranchOptions& options);

    static ::media::Result<MediaAudioSourceBranchEndpoints> buildSource(
        MediaGraph& graph, const MediaAudioEncodeBranchOptions& options,
        MediaEndpoint outputEncoderCodec);
    static ::media::Result<MediaOutputEncoderEndpoints> buildOutputEncoder(
        MediaGraph& graph, const MediaAudioOutputEncoderOptions& options);

private:
    MediaAudioEncodeBranchBuilder() = default;
};

} // namespace media::ffmpeg::graph
