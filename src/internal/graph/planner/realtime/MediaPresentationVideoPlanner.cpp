#include "MediaPresentationVideoPlanner.h"
#include "MediaPreparedVideoSurface.h"
#include "internal/graph/planner/capability/MediaVideoCapabilityScanner.h"
#include "internal/graph/planner/MediaVideoFilterExecutionPlanner.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <algorithm>
#include <limits>

namespace media::ffmpeg::graph {

Result<MediaPresentationVideoPlan> MediaPresentationVideoPlanner::select(
    const MediaInputVideoStreamInfo& stream, const MediaVideoSourceTiming& timing)
{
    using Source = Result<MediaPresentationVideoPlan>;
    const MediaSize size{stream.width, stream.height};
    auto target = MediaVideoCapabilityScanner::hardwareFrameTarget(MediaHardwareDeviceKind::RKMPP, size);
    if (!target) return Source::failure(target.error());
    auto ranked = MediaPipelinePlanner::planVideoSourceCandidates(stream,
        {size, size, timing, true, stream.frameRate}, target.value());
    if (!ranked) return Source::failure(ranked.error());
    auto selected = std::find_if(ranked.value().begin(), ranked.value().end(),
        [](const auto& plan) { return plan.available && plan.allHardware &&
            plan.transferDirection == MediaHardwareTransferDirection::None; });
    if (selected == ranked.value().end())
        return Source::failure(ErrorInfo::unsupported("No direct hardware presentation candidate"));
    return Source::success({std::move(target).value(), std::move(*selected)});
}

Result<AVPixelFormat> MediaPresentationVideoPlanner::verifySurface(MediaVideoSourcePlan& plan, AVFrame& first,
    const MediaInputVideoStreamInfo& stream, AVRational packetTimeBase,
    const MediaHardwareDescriptor& target,
    const MediaVideoSourceTiming& timing)
{
    using Format = Result<AVPixelFormat>;
    if (!plan.decoderReadiness || !first.hw_frames_ctx ||
        !std::holds_alternative<MediaSynchronousFrameProducerFacts>(*plan.decoderReadiness))
        return Format::failure(ErrorInfo::unsupported("Display probe requires synchronous hardware frame ownership"));
    auto references = mediaVideoFrameProducerMaximumExtendedReferences(*plan.decoderReadiness);
    if (!references) return Format::failure(ErrorInfo::unsupported("Missing display decoder reference bound"));
    auto storage = MediaVideoFrameOwnershipStoragePlanner::plan({
        *references, true, MediaVideoFrameReadiness::Kind::Completed});
    if (!storage) return Format::failure(storage.error());
    plan.decoderOwnershipStorage = storage.value();
    auto bootstrap = MediaPreparationMemoryResource::bootstrapStorageBytes();
    if (!bootstrap) return Format::failure(bootstrap.error());
    // One synchronous filter submission holds one input reference snapshot.
    auto total = MediaCheckedArithmetic::add(bootstrap.value(), storage.value().referenceSnapshotBytes,
        "display probe reference storage");
    if (!total) return Format::failure(total.error());
    if (total.value() > std::numeric_limits<std::size_t>::max())
        return Format::failure(ErrorInfo::invalidArgument("Display reference storage exceeds address space"));
    auto budget = MediaPreparationStorageBudget::create(static_cast<std::size_t>(total.value()),
        MediaStandalonePreparationStorage{}, MediaStorageReleaseUnobserved{});
    if (!budget) return Format::failure(budget.error());
    auto resource = MediaPreparationMemoryResource::create(budget.value());
    if (!resource) return Format::failure(resource.error());
    auto surface = MediaPreparedVideoSurface::prepare(plan, first, resource.value(),
        stream, packetTimeBase, target, timing);
    if (!surface) return Format::failure(surface.error());
    if (auto ready = surface.value().readiness.ensureCompleted(); !ready)
        return Format::failure(ready.error());
    const auto& frame = *surface.value().frame;
    if (!frame.hw_frames_ctx || !frame.hw_frames_ctx->data ||
        !plan.preparedFilterSurfaceBytes || !*plan.preparedFilterSurfaceBytes)
        return Format::failure(ErrorInfo::unsupported("Missing independent display surface allocation"));
    const auto& pool = *reinterpret_cast<const AVHWFramesContext*>(frame.hw_frames_ctx->data);
    if (pool.sw_format == AV_PIX_FMT_NONE)
        return Format::failure(ErrorInfo::unsupported("Display frame pool lacks a surface format"));
    if (!plan.filterExecution)
        return Format::failure(ErrorInfo::notInitialized("Missing verified display filter execution"));
    auto copy = MediaVideoFilterExecutionPlanner::sourceCopy(stream.frameRate,
        stream.sampleAspectRatio, plan.filterExecution->output);
    if (!copy) return Format::failure(copy.error());
    if (!plan.filterExecution->inputConsumption)
        return Format::failure(ErrorInfo::notInitialized("Missing display filter consumption evidence"));
    copy.value().inputConsumption = plan.filterExecution->inputConsumption;
    plan.filterExecution = std::move(copy).value();
    return Format::success(pool.sw_format);
}

} // namespace media::ffmpeg::graph
