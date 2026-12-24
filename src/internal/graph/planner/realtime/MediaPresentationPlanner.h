#pragma once

#include "internal/graph/nodes/video/VideoPresentationNode.h"
#include "internal/graph/planner/video/MediaVideoBranchConnectionsPlanner.h"
#include "internal/graph/runtime/capture/MediaCaptureInput.h"
#include "internal/graph/model/MediaThreadingPolicy.h"
#include "internal/graph/model/MediaRealtimeEdgePolicySet.h"

namespace media::ffmpeg::graph {

struct MediaPipelinePlan;
struct MediaPacketPresentationSource;

struct MediaPresentationBranch {
    std::unique_ptr<VideoPresentationTarget> target;
    MediaEdgePolicy formatEdge;
    MediaEdgePolicy frameEdge;
    std::uint64_t retainedFrames;
};

struct MediaSharedPresentationPlan {
    MediaPresentationBranch display;
    MediaVideoBranchRole producer;
};

struct MediaPresentationPlan {
    MediaPresentationBranch display;
    MediaThreadingPolicy threading;
    std::uint32_t captureBuffers;
    std::uint64_t frameBytes;
    std::uint64_t retainedFrames;
};

class MediaPresentationPlanner final {
public:
    static Result<MediaPresentationBranch> planBranch(
        const std::string& portId, int width, int height, AVPixelFormat surfaceFormat,
        const MediaPacketPresentationSource* packet);
    static Result<MediaSharedPresentationPlan> planShared(
        const MediaPipelinePlan& video, const MediaCaptureInputFacts* capture, const std::string& portId);
    static Result<MediaPresentationPlan> planCapture(
        const MediaCaptureInputFacts& input, const std::string& portId);
};
} // namespace media::ffmpeg::graph
