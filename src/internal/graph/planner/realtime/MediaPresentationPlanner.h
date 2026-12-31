#pragma once

#include "internal/graph/nodes/video/VideoPresentationNode.h"
#include "internal/graph/planner/video/MediaVideoBranchConnectionsPlanner.h"
#include "internal/graph/runtime/capture/MediaCaptureInput.h"
#include "internal/graph/model/MediaThreadingPolicy.h"
#include "internal/graph/model/MediaTranscodeStreamSet.h"
#include "internal/graph/model/MediaRealtimeEdgePolicySet.h"

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace media::ffmpeg::graph {

struct MediaPipelinePlan;
struct MediaPacketPresentationSource;
struct MediaPreparedPresentationPorts;

struct MediaPresentationEndpoint {
    std::string portId;
    std::unique_ptr<VideoPresentationTarget> target;
};

struct MediaPresentationBranches {
    std::vector<MediaPresentationEndpoint> targets;
    MediaEdgePolicy formatEdge;
    MediaEdgePolicy frameEdge;
    std::uint64_t retainedFrames;
};

struct MediaSharedPresentationPlan {
    MediaPresentationBranches display;
    MediaVideoBranchRole producer;
};

struct MediaPresentationPlan {
    MediaPresentationBranches display;
    MediaThreadingPolicy threading;
    std::uint32_t captureBuffers;
    std::uint64_t frameBytes;
    std::uint64_t retainedFrames;
};

class MediaPresentationPlanner final {
public:
    static std::string sinkIdentity(std::size_t index);
    static Result<std::shared_ptr<MediaPreparedPresentationPorts>> preparePorts(std::span<const std::string> ports);
    static Result<MediaPresentationBranches> planBranches(
        MediaPreparedPresentationPorts& prepared, int width, int height, AVPixelFormat surfaceFormat,
        const MediaPacketPresentationSource* packet);
    static Result<MediaSharedPresentationPlan> planShared(
        const MediaPipelinePlan& video, const MediaCaptureInputFacts* capture,
        MediaTranscodeStreamSet streams, MediaPreparedPresentationPorts& prepared);
    static Result<MediaPresentationPlan> planCapture(
        const MediaCaptureInputFacts& input, MediaPreparedPresentationPorts& prepared);
};
} // namespace media::ffmpeg::graph
