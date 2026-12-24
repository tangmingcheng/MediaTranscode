#include "MediaPresentationPlanner.h"
#include "internal/graph/planner/MediaPipelinePlanner.h"
extern "C" {
#include <libavutil/pixdesc.h>
}
#include "MediaNodeReferenceRetentionPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeEdgePolicyPlanner.h"
#ifdef MT_HAVE_DRM_PRESENTATION
#include "internal/display/drm/DrmPresentationTarget.h"
#elif defined(_WIN32)
#include "internal/display/windows/WindowsPresentationTarget.h"
#endif
#include <limits>

namespace media::ffmpeg::graph {

Result<MediaPresentationBranch> MediaPresentationPlanner::planBranch(
    const std::string& portId, int width, int height, AVPixelFormat surfaceFormat,
    [[maybe_unused]] const MediaPacketPresentationSource* packet)
{
    using Branch = Result<MediaPresentationBranch>;
    if (portId.empty() || width <= 0 || height <= 0 || surfaceFormat == AV_PIX_FMT_NONE)
        return Branch::failure(ErrorInfo::invalidArgument("missing presentation surface or port facts"));
#ifdef MT_HAVE_DRM_PRESENTATION
    auto target = media::display::planDrmPresentation(portId, width, height, surfaceFormat);
#elif defined(_WIN32)
    if (!packet) return Branch::failure(ErrorInfo::unsupported("Windows display requires a prepared CUDA packet source"));
    auto target = media::display::planWindowsPresentation(portId, *packet);
#endif
#if defined(MT_HAVE_DRM_PRESENTATION) || defined(_WIN32)
    if (!target) return Branch::failure(target.error());
    MediaGraphQueueParameters queues{};
    queues.metadata = 1; // Single format publication.
    queues.frame = 1; // Only the newest pending frame is useful to this sink.
    const auto edges = MediaRealtimeEdgePolicyPlanner::plan(queues);
    const std::uint64_t pending[] = {edges.videoFrame.queuePolicy.capacity};
    auto retained = MediaNodeReferenceRetentionPlanner::plan(
        {MediaNodeKind::VideoPresentation, pending, {}, {}, {}});
    if (!retained) return Branch::failure(retained.error());
    return Branch::success({std::move(target).value(), edges.metadata, edges.videoFrame, retained.value()});
#else
    return Branch::failure(ErrorInfo::unsupported("no HDMI presentation backend in this build"));
#endif
}

Result<MediaSharedPresentationPlan> MediaPresentationPlanner::planShared(
    const MediaPipelinePlan& video, const MediaCaptureInputFacts* capture, const std::string& portId)
{
    using Branch = Result<MediaSharedPresentationPlan>;
    const auto& shared = video.sharedSource;
    if (video.branchMode != MediaBranchMode::TranscodeFrame || !shared)
        return Branch::failure(ErrorInfo::unsupported("Display requires a planned shared video source"));
    const auto bind = [&](MediaVideoBranchRole producer, int width, int height, AVPixelFormat format) {
        auto display = planBranch(portId, width, height, format, nullptr);
        if (!display) return Branch::failure(display.error());
        return Branch::success({std::move(display).value(), producer});
    };
    if (capture) {
        // The capture adapter already publishes independent surfaces outside its DMA ring.
        if (!capture->hardwareSurfaceFormat || !capture->videoImageBytes || shared->copy ||
            shared->allocation != MediaVideoSourceAllocation::DecoderOutput)
            return Branch::failure(ErrorInfo::unsupported("Shared capture requires independent hardware frames"));
        return bind(MediaVideoBranchRole::Frame, capture->width, capture->height, *capture->hardwareSurfaceFormat);
    }
    const auto& decoded = video.selected.decoder.outputFrame;
    if (!decoded || !decoded->isHardwareBacked() || !decoded->size.isValid())
        return Branch::failure(ErrorInfo::unsupported("Display requires a shared hardware video source"));
    if (decoded->deviceKind != MediaHardwareDeviceKind::RKMPP ||
        shared->allocation != MediaVideoSourceAllocation::IndependentFilterOutput ||
        shared->copyImplementation != MediaVideoFilterImplementation::Rga ||
        !shared->copy || !shared->copy->valid() ||
        shared->copy->output.allocation != MediaVideoFilterAllocation::IndependentOutputPool ||
        shared->copy->output.completion != MediaVideoFilterCompletion::SynchronousOnReturn)
        return Branch::failure(ErrorInfo::unsupported("Shared display lacks verified hardware surface isolation"));
    // The source isolation pass preserves geometry and layout before any encoder scaling.
    return bind(MediaVideoBranchRole::SourceCopy, decoded->size.width, decoded->size.height,
        av_get_pix_fmt(decoded->surfacePixelFormat.c_str()));
}

Result<MediaPresentationPlan> MediaPresentationPlanner::planCapture(
    const MediaCaptureInputFacts& input, const std::string& portId)
{
    using Plan = Result<MediaPresentationPlan>;
    if (!input.videoImageBytes || !input.deviceResidentVideoBuffers ||
        input.frameRate.num <= 0 || input.frameRate.den <= 0)
        return Plan::failure(ErrorInfo::invalidArgument("missing capture buffer or timing facts"));
    if (!input.hardwareSurfaceFormat)
        return Plan::failure(ErrorInfo::unsupported("capture has no independent hardware surfaces"));
    auto branch = planBranch(portId, input.width, input.height, *input.hardwareSurfaceFormat, nullptr);
    if (!branch) return Plan::failure(branch.error());
    // The receiver rotates its own buffers plus one dequeued and one completion.
    constexpr unsigned completion = 1;
    const auto ring = uint64_t(input.deviceResidentVideoBuffers) + completion + completion;
    if (ring > std::numeric_limits<int>::max())
        return Plan::failure(ErrorInfo::invalidArgument("capture buffer count overflow"));
    // Capture processing and pending publication are upstream of the display edge.
    const auto retained = completion + completion + branch.value().retainedFrames;
    MediaThreadingPolicy workers{};
    workers.mode = MediaThreadingMode::PerNodeWorker;
    workers.maxWorkerThreads = 2; // One capture node and one presentation node.
    return Plan::success({std::move(branch).value(),
        workers, static_cast<std::uint32_t>(ring), input.videoImageBytes, retained});
}
} // namespace media::ffmpeg::graph
