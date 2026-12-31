#include "MediaPresentationVideoPlanner.h"
#include "MediaPreparedVideoSurface.h"
#include "MediaSourceFrameOwnershipStoragePlanner.h"
#include "internal/graph/planner/capability/MediaVideoCapabilityScanner.h"
#include "internal/graph/planner/MediaVideoFilterExecutionPlanner.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <algorithm>
#include <limits>

namespace media::ffmpeg::graph {

Result<MediaPresentationVideoPlan> MediaPresentationVideoPlanner::select(
    const MediaInputVideoStreamInfo& stream, const MediaVideoSourceTiming& timing,
    MediaPacketIngressEvidence ingress)
{
    using Source = Result<MediaPresentationVideoPlan>;
    const MediaSize size{stream.width, stream.height};
#if defined(_WIN32)
    constexpr auto device = MediaHardwareDeviceKind::CUDA;
#else
    constexpr auto device = MediaHardwareDeviceKind::RKMPP;
#endif
    auto target = MediaVideoCapabilityScanner::hardwareFrameTarget(device, size);
    if (!target) return Source::failure(target.error());
    auto ranked = MediaPipelinePlanner::planVideoSourceCandidates(stream,
        {size, std::nullopt, timing, true, stream.frameRate}, target.value());
    if (!ranked) return Source::failure(ranked.error());
    auto selected = std::find_if(ranked.value().begin(), ranked.value().end(),
        [](const auto& plan) { return plan.available && plan.allHardware &&
            plan.transferDirection == MediaHardwareTransferDirection::None; });
    if (selected == ranked.value().end())
        return Source::failure(ErrorInfo::unsupported("No direct hardware presentation candidate"));
    // Direct presentation has no synchronized AU contract. Only measured
    // transport input can attach a receive observation to a decoded picture.
    selected->decoderLineagePropagation = ingress == MediaPacketIngressEvidence::TransportRead
        ? MediaVideoLineagePropagation::CodecCopyOpaque : MediaVideoLineagePropagation::SubmissionOrder;
    return Source::success({std::move(target).value(), std::move(*selected)});
}

Result<MediaPresentationSurface> MediaPresentationVideoPlanner::verifySurface(MediaVideoSourcePlan& plan, AVFrame& first,
    const MediaInputVideoStreamInfo& stream, AVRational packetTimeBase,
    const MediaHardwareDescriptor& target,
    const MediaVideoSourceTiming& timing)
{
    using Format = Result<MediaPresentationSurface>;
    if (!plan.decoderReadiness || !plan.decoderOutputAllocation || !first.hw_frames_ctx)
        return Format::failure(ErrorInfo::notInitialized("Missing display decoder allocation or readiness"));
    const bool independent = plan.decoderOutputAllocation->independentOfDecoderSurfaces();
    const bool cuda = std::holds_alternative<MediaCudaFrameProducerFacts>(*plan.decoderReadiness);
    if (independent) {
        // The display consumes the original geometry. Elide only an identity
        // stage, after the opened decoder proves independent surface ownership.
        if (!plan.decoder.outputFrame || *plan.decoder.outputFrame != target ||
            (plan.filterActive && (!plan.filter.filterName.starts_with("passthrough") ||
             !plan.filter.inputFrame || !plan.filter.outputFrame ||
             *plan.filter.inputFrame != target || *plan.filter.outputFrame != target)))
            return Format::failure(ErrorInfo::unsupported("Display decoder is not in the target frame domain"));
        plan.filterActive = false;
        plan.filter = {};
        const auto propagation = plan.decoderLineagePropagation;
        auto execution = MediaPipelinePlanner::materializeSourceExecutionContract(plan, timing, stream.frameRate);
        plan.decoderLineagePropagation = propagation;
        if (!execution) return Format::failure(execution.error());
    } else if (cuda || !plan.filterActive) {
        return Format::failure(ErrorInfo::unsupported("Borrowed display surfaces require synchronous isolation"));
    }
    auto references = mediaVideoFrameProducerMaximumExtendedReferences(*plan.decoderReadiness);
    if (!references) return Format::failure(ErrorInfo::unsupported("Missing display decoder reference bound"));
    auto storage = MediaVideoFrameOwnershipStoragePlanner::plan({
        *references, true, cuda ? MediaVideoFrameReadiness::Kind::CudaEvent : MediaVideoFrameReadiness::Kind::Completed});
    if (!storage) return Format::failure(storage.error());
    plan.decoderOwnershipStorage = storage.value();
    auto bootstrap = MediaPreparationMemoryResource::bootstrapStorageBytes();
    if (!bootstrap) return Format::failure(bootstrap.error());
    // Synchronous isolation holds an input snapshot. A directly published
    // frame instead owns the decoder event and its completion attachments.
    std::uint64_t probeBytes = storage.value().referenceSnapshotBytes;
    if (independent) {
        auto owners = MediaSourceFrameOwnershipStoragePlanner::plan(storage.value(), std::nullopt, 1, std::nullopt);
        if (!owners) return Format::failure(owners.error());
        probeBytes = owners.value().bytes;
    }
    auto total = MediaCheckedArithmetic::add(bootstrap.value(), probeBytes, "display probe reference storage");
    if (!total) return Format::failure(total.error());
    if (total.value() > std::numeric_limits<std::size_t>::max())
        return Format::failure(ErrorInfo::invalidArgument("Display reference storage exceeds address space"));
    auto budget = MediaPreparationStorageBudget::create(static_cast<std::size_t>(total.value()),
        MediaStandalonePreparationStorage{}, MediaStorageReleaseUnobserved{});
    if (!budget) return Format::failure(budget.error());
    auto resource = MediaPreparationMemoryResource::create(budget.value());
    if (!resource) return Format::failure(resource.error());
    // A CUDA readiness attachment must not outlive the probe allocation
    // resource or mutate the frame used for decoder replay.
    ::media::ffmpeg::FramePtr probe;
    if (independent) {
        probe.reset(av_frame_clone(&first));
        if (!probe) return Format::failure(ErrorInfo::allocationFailed("Display decoder probe reference"));
    }
    auto surface = MediaPreparedVideoSurface::prepare(plan, independent ? *probe : first, resource.value(),
        stream, packetTimeBase, target, timing);
    if (!surface) return Format::failure(surface.error());
    if (auto ready = surface.value().readiness.ensureCompleted(); !ready)
        return Format::failure(ready.error());
    const auto& frame = *surface.value().frame;
    if (!frame.hw_frames_ctx || !frame.hw_frames_ctx->data ||
        (!independent && (!plan.preparedFilterSurfaceBytes || !*plan.preparedFilterSurfaceBytes)))
        return Format::failure(ErrorInfo::unsupported("Missing independent display surface allocation"));
    const auto& pool = *reinterpret_cast<const AVHWFramesContext*>(frame.hw_frames_ctx->data);
    if (pool.sw_format == AV_PIX_FMT_NONE)
        return Format::failure(ErrorInfo::unsupported("Display frame pool lacks a surface format"));
    if (independent) return Format::success(MediaPresentationSurface::read(pool.sw_format, frame));
    if (!plan.filterExecution)
        return Format::failure(ErrorInfo::notInitialized("Missing verified display filter execution"));
    auto copy = MediaVideoFilterExecutionPlanner::sourceCopy(stream.frameRate,
        stream.sampleAspectRatio, plan.filterExecution->output, MediaVideoFrameLineageProduct::CanonicalInterval);
    if (!copy) return Format::failure(copy.error());
    if (!plan.filterExecution->inputConsumption)
        return Format::failure(ErrorInfo::notInitialized("Missing display filter consumption evidence"));
    copy.value().inputConsumption = plan.filterExecution->inputConsumption;
    plan.filterExecution = std::move(copy).value();
    return Format::success(MediaPresentationSurface::read(pool.sw_format, frame));
}

} // namespace media::ffmpeg::graph
