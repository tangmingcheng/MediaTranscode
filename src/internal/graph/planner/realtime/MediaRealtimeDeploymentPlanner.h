#pragma once
#include "internal/graph/planner/realtime/MediaMpegTsProducerPlan.h"

#include "internal/graph/planner/realtime/MediaPreparedEmissionResolver.h"
#include "internal/graph/planner/realtime/MediaRealtimeDeploymentEnvelope.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpTranscodeRequest.h"
#include "internal/graph/planner/realtime/MediaWireTrafficEnvelope.h"

namespace media::ffmpeg::graph {

struct MediaRealtimeDeploymentBasePlan final {
    MediaRealtimeDeploymentServiceScope serviceScope;
    MediaRealtimeDeploymentMtuFact mtu;
    MediaRealtimeDeploymentLocalPortRange localPorts;
    MediaRealtimeDeploymentLatencyBudget latency;
    MediaRealtimeDeploymentObservationBudget observation;
    MediaRealtimeTransportTimingPlan transportTiming;
    std::optional<MediaRealtimeRtcpSessionCapability> rtcpSession;
    MediaWireTrafficEnvelope admittedWire;
    std::uint64_t provisionedWireCapacityBytesPerSecond = 0;
    MediaDatagramProtocolLayout protocolLayout = MediaDatagramProtocolLayout::Unknown;
    std::vector<MediaRawRtpProducerPlan> rawRtpProducers;
    std::optional<MediaMpegTsProducerPlan> mpegTsProducer;
};

class MediaRealtimeDeploymentPlanner final {
public:
    static ::media::Result<MediaRealtimeDeploymentBasePlan> planBase(
        const MediaRealtimeRtpTranscodeRequest& request,
        const MediaPreparedRealtimeEmissionSet& emission);

    static ::media::Result<MediaRealtimeDeploymentEnvelope> complete(
        MediaRealtimeDeploymentBasePlan base);

    // Only for planner-owned products, never for decoding an admitted template.
    static ::media::Result<MediaRealtimeDeploymentEnvelope> admitNetworkResources(
        MediaRealtimeDeploymentEnvelopeEncoding deployment,
        const MediaWireTrafficEnvelope& wire);

private:
    MediaRealtimeDeploymentPlanner() = delete;
};

} // namespace media::ffmpeg::graph
