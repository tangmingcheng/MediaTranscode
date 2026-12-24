#pragma once

#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/planner/realtime/MediaRealtimeCompositionSourcePlan.h"
#include "internal/graph/builder/segments/MediaRealtimeAvSyncInputEndpoints.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpTranscodePlanner.h"

namespace media::ffmpeg::graph {

// Packet input requires only ingress policies, independent of the output transport.
struct MediaVideoPacketInputPolicies final {
    const MediaRealtimeEdgePolicySet& edges;
    const MediaEdgePolicy& ingressPacket;
    bool normalizePacketCopy;
};

struct MediaRealtimeInputGraph final {
    MediaEndpoint videoFormat;
    MediaEndpoint audioFormat;
    MediaEndpoint videoPacket;
    MediaNodeId videoPacketProducer;
    MediaEndpoint videoFrame;
    MediaEndpoint videoSourceCodec;
    MediaEndpoint audioFrame;
    MediaEndpoint audioPacket;
    std::optional<MediaRealtimeAvSyncInputEndpoints> synchronized;
    std::vector<MediaNodeId> sourceMembers;
};

class MediaRealtimeInputGraphBuilder final {
public:
    static Result<MediaRealtimeInputGraph> appendVideoPackets(
        MediaGraph& graph, const std::string& prefix, RealtimeInputType type,
        const MediaRealtimeRtpInputNodePlan& input, int streamIndex,
        MediaBranchMode mode, const MediaVideoPacketInputPolicies& policies);
    static ::media::Result<MediaRealtimeInputGraph> appendCapture(
        MediaGraph& graph, const std::string& prefix, const MediaCaptureInputPlan& capture);
    static ::media::Result<MediaRealtimeInputGraph> append(
        MediaGraph& graph, const std::string& prefix,
        const MediaRealtimeRtpTranscodePlan& plan);
    static ::media::Result<MediaRealtimeInputGraph> append(
        MediaGraph& graph, const std::string& prefix,
        const MediaRealtimeCompositionSourcePlan& plan);
};

} // namespace media::ffmpeg::graph
