#include "MediaPresentationPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeEdgePolicyPlanner.h"
#ifdef MT_HAVE_DRM_PRESENTATION
#include "internal/display/drm/DrmPresentationTarget.h"
#endif
#include <limits>

namespace media::ffmpeg::graph {

Result<MediaPresentationPlan> MediaPresentationPlanner::planCapture(
    const MediaCaptureInputFacts& input, const std::string& portId)
{
    using Plan = Result<MediaPresentationPlan>;
    if (portId.empty() || input.width <= 0 || input.height <= 0 ||
        !input.videoImageBytes || !input.deviceResidentVideoBuffers ||
        input.frameRate.num <= 0 || input.frameRate.den <= 0)
        return Plan::failure(ErrorInfo::invalidArgument("missing presentation source or port facts"));
    if (!input.hardwareSurfaceFormat)
        return Plan::failure(ErrorInfo::unsupported("capture has no independent hardware surfaces"));
#ifdef MT_HAVE_DRM_PRESENTATION
    auto target = media::display::planDrmPresentation(portId, input.width, input.height,
        *input.hardwareSurfaceFormat);
    if (!target) return Plan::failure(target.error());
    // The receiver rotates its own buffers plus one dequeued and one completion.
    constexpr unsigned completion = 1;
    const auto ring = uint64_t(input.deviceResidentVideoBuffers) + completion + completion;
    if (ring > std::numeric_limits<int>::max())
        return Plan::failure(ErrorInfo::invalidArgument("capture buffer count overflow"));
    MediaGraphQueueParameters queues{};
    queues.metadata = 1; // Single format publication.
    queues.frame = completion; // Retain only the most recent completed picture.
    auto edges = MediaRealtimeEdgePolicyPlanner::plan(queues);
    // One frame in capture, one pending publication, one on the edge,
    // one being committed and one still scanned out.
    const auto retained = completion + completion + edges.videoFrame.queuePolicy.capacity + 2;
    MediaThreadingPolicy workers{};
    workers.mode = MediaThreadingMode::PerNodeWorker;
    workers.maxWorkerThreads = 2; // One capture node and one presentation node.
    return Plan::success({{std::move(target).value(), edges.metadata, edges.videoFrame},
        workers, static_cast<std::uint32_t>(ring), input.videoImageBytes, retained});
#else
    return Plan::failure(ErrorInfo::unsupported("no HDMI presentation backend in this build"));
#endif
}
} // namespace media::ffmpeg::graph
