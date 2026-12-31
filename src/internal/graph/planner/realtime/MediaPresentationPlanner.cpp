#include "MediaPresentationPlanner.h"
#include "internal/graph/planner/MediaPipelinePlanner.h"
extern "C" {
#include <libavutil/pixdesc.h>
}
#include "MediaNodeReferenceRetentionPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeEdgePolicyPlanner.h"
#ifdef MT_HAVE_DRM_PRESENTATION
#include "internal/display/drm/DrmPresentationTarget.h"
#include "internal/display/drm/DrmScanoutLease.h"
#include "internal/display/drm/DrmPortLease.h"
#elif defined(_WIN32)
#include "internal/display/windows/WindowsPresentationTarget.h"
#endif
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <limits>
#include <set>
#include <string_view>

namespace media::ffmpeg::graph {

std::string MediaPresentationPlanner::sinkIdentity(std::size_t index)
{
    return "output.display." + std::to_string(index);
}

struct MediaPreparedPresentationPorts {
    std::vector<std::string> ids;
#ifdef MT_HAVE_DRM_PRESENTATION
    std::unique_ptr<media::display::DrmScanoutLease::PlanningCards> cards;
    std::vector<std::unique_ptr<media::display::DrmPortLease>> leases;
#endif
};

Result<std::shared_ptr<MediaPreparedPresentationPorts>> MediaPresentationPlanner::preparePorts(
    std::span<const std::string> ports)
{
    using Plan = Result<std::shared_ptr<MediaPreparedPresentationPorts>>;
    if (ports.empty()) return Plan::failure(ErrorInfo::invalidArgument("missing presentation ports"));
    std::set<std::string_view> unique;
    for (const auto& id : ports) {
        if (id.empty() || !unique.insert(id).second)
            return Plan::failure(ErrorInfo::invalidArgument("HDMI outputs require distinct non-empty port_id values"));
    }
    auto prepared = std::make_shared<MediaPreparedPresentationPorts>();
    prepared->ids.assign(ports.begin(), ports.end());
#ifdef MT_HAVE_DRM_PRESENTATION
    auto cards = media::display::DrmScanoutLease::PlanningCards::acquire(ports);
    if (!cards) return Plan::failure(cards.error());
    prepared->cards = std::move(cards).value();
    for (const auto& id : ports) {
        auto lease = media::display::DrmPortLease::acquire(id);
        auto failure = [&](ErrorInfo error) {
            error.message = "HDMI port_id=" + id + " " + error.message;
            return Plan::failure(std::move(error));
        };
        if (!lease) return failure(lease.error());
        if (auto status = prepared->cards->probe(*lease.value()); !status)
            return failure(status.error());
        prepared->leases.push_back(std::move(lease).value());
    }
#endif
    return Plan::success(std::move(prepared));
}

Result<MediaPresentationBranches> MediaPresentationPlanner::planBranches(
    MediaPreparedPresentationPorts& prepared, int width, int height, AVPixelFormat surfaceFormat,
    [[maybe_unused]] const MediaPacketPresentationSource* packet)
{
    const auto& ports = prepared.ids;
    using Plan = Result<MediaPresentationBranches>;
    if (ports.empty() || width <= 0 || height <= 0 || surfaceFormat == AV_PIX_FMT_NONE)
        return Plan::failure(ErrorInfo::invalidArgument("missing presentation surface or port facts"));
    MediaGraphQueueParameters queues{};
    queues.metadata = 1; // Single format publication.
    queues.frame = 1; // Only the newest pending frame is useful to this sink.
    const auto edges = MediaRealtimeEdgePolicyPlanner::plan(queues);
    const std::uint64_t pending[] = {edges.videoFrame.queuePolicy.capacity};
    auto retained = MediaNodeReferenceRetentionPlanner::plan(
        {MediaNodeKind::VideoPresentation, pending, {}, {}, {}});
    if (!retained) return Plan::failure(retained.error());
    auto total = MediaCheckedArithmetic::multiply(retained.value(), ports.size(), "display surface owners");
    if (!total) return Plan::failure(total.error());
#if defined(MT_HAVE_DRM_PRESENTATION) || defined(_WIN32)
    MediaPresentationBranches branches{{}, edges.metadata, edges.videoFrame, total.value()};
    branches.targets.reserve(ports.size());
    for (std::size_t i = 0; i < ports.size(); ++i) {
        const auto& port = ports[i];
#ifdef MT_HAVE_DRM_PRESENTATION
        auto target = media::display::planDrmPresentation(std::move(prepared.leases.at(i)), width, height, surfaceFormat);
#else
        if (!packet) return Plan::failure(ErrorInfo::unsupported("Windows display requires a prepared CUDA packet source"));
        auto target = media::display::planWindowsPresentation(port, *packet);
#endif
        if (!target) {
            auto error = target.error();
            error.message = "HDMI port_id=" + port + " " + error.message;
            return Plan::failure(std::move(error));
        }
        branches.targets.push_back({port, std::move(target).value()});
    }
    return Plan::success(std::move(branches));
#else
    return Plan::failure(ErrorInfo::unsupported("no HDMI presentation backend in this build"));
#endif
}

Result<MediaSharedPresentationPlan> MediaPresentationPlanner::planShared(
    const MediaPipelinePlan& video, const MediaCaptureInputFacts* capture,
        MediaTranscodeStreamSet streams, MediaPreparedPresentationPorts& prepared)
{
    using Branch = Result<MediaSharedPresentationPlan>;
    const auto& shared = video.sharedSource;
    if (video.branchMode != MediaBranchMode::TranscodeFrame || !shared)
        return Branch::failure(ErrorInfo::unsupported("Display requires a planned shared video source"));
    const auto bind = [&](MediaVideoBranchRole producer, int width, int height, AVPixelFormat format) {
        auto display = planBranches(prepared, width, height, format, nullptr);
        if (!display) return Branch::failure(display.error());
        return Branch::success({std::move(display).value(), producer});
    };
    if (capture) {
        // The capture adapter already publishes independent surfaces outside its DMA ring.
        if (!capture->hardwareSurfaceFormat || !capture->videoImageBytes || shared->copy ||
            shared->allocation != MediaVideoSourceAllocation::DecoderOutput)
            return Branch::failure(ErrorInfo::unsupported("Shared capture requires independent hardware frames"));
        // The synchronized release extractor has one atomic consumer. Observe
        // the exact same capture surface after that consumer has forwarded it.
        const bool synchronized = streams == MediaTranscodeStreamSet::AudioVideo;
        if (synchronized && video.selected.transferDirection != MediaHardwareTransferDirection::None)
            return Branch::failure(ErrorInfo::unsupported("Capture preview requires hardware frame forwarding"));
        return bind(synchronized ? MediaVideoBranchRole::Transfer : MediaVideoBranchRole::Frame,
            capture->width, capture->height, *capture->hardwareSurfaceFormat);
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
    const MediaCaptureInputFacts& input, MediaPreparedPresentationPorts& prepared)
{
    const auto& ports = prepared.ids;
    using Plan = Result<MediaPresentationPlan>;
    if (!input.videoImageBytes || !input.deviceResidentVideoBuffers ||
        input.frameRate.num <= 0 || input.frameRate.den <= 0)
        return Plan::failure(ErrorInfo::invalidArgument("missing capture buffer or timing facts"));
    if (!input.hardwareSurfaceFormat)
        return Plan::failure(ErrorInfo::unsupported("capture has no independent hardware surfaces"));
    auto branch = planBranches(prepared, input.width, input.height, *input.hardwareSurfaceFormat, nullptr);
    if (!branch) return Plan::failure(branch.error());
    // The receiver rotates its own buffers plus one dequeued and one completion.
    constexpr unsigned completion = 1;
    const auto ring = uint64_t(input.deviceResidentVideoBuffers) + completion + completion;
    if (ring > std::numeric_limits<int>::max())
        return Plan::failure(ErrorInfo::invalidArgument("capture buffer count overflow"));
    // Capture processing and pending publication are upstream of the display edge.
    auto retained = MediaCheckedArithmetic::add(branch.value().retainedFrames, completion + completion,
        "capture and presentation frame owners");
    if (!retained) return Plan::failure(retained.error());
    if (ports.size() == std::numeric_limits<std::size_t>::max())
        return Plan::failure(ErrorInfo::invalidArgument("capture presentation worker count overflow"));
    MediaThreadingPolicy workers{};
    workers.mode = MediaThreadingMode::PerNodeWorker;
    workers.maxWorkerThreads = 1 + ports.size(); // One capture node plus one worker per display.
    return Plan::success({std::move(branch).value(),
        workers, static_cast<std::uint32_t>(ring), input.videoImageBytes, retained.value()});
}
} // namespace media::ffmpeg::graph
