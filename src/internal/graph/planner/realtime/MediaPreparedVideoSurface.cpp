#include "MediaRtpPreparedSurface.h"
#include "internal/graph/builder/video/VideoFilterGraphBuilder.h"
#include "internal/graph/planner/capability/MediaVideoSourceProducerAdapter.h"
#include "internal/graph/planner/MediaVideoFilterExecutionPlanner.h"
#include "internal/graph/nodes/video/MediaVideoFrameContractValidator.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoCanvasAdapter.h"

extern "C" {
#include <libavfilter/buffersrc.h>
#include <libavfilter/buffersink.h>
}

namespace media::ffmpeg::graph {

::media::Result<MediaRtpPreparedSurface> MediaRtpPreparedSurface::prepare(
    MediaVideoSourcePlan& plan, AVFrame& firstFrame,
    const std::shared_ptr<MediaPreparationMemoryResource>& resource,
    const MediaRealtimeRawInputPlan& raw, const MediaHardwareDescriptor& target,
    const MediaVideoSourceTiming& timing)
{
    using Result = ::media::Result<MediaRtpPreparedSurface>;
    if (!plan.decoderReadiness)
        return Result::failure(ErrorInfo::notInitialized("Prepared decoder producer authority missing"));
    auto ready = captureMediaVideoFrameReadiness(firstFrame, resource, *plan.decoderReadiness, nullptr);
    if (!ready) return Result::failure(ready.error());
    const auto& inputReadiness = ready.value();
    if (!plan.filterActive) {
        if (plan.decoderOutputAllocation && !plan.decoderOutputAllocation->independentOfDecoderSurfaces())
            return Result::failure(::media::ErrorInfo::unsupported("Borrowed decoder surfaces require a planned independent tile filter"));
        auto frame = ::media::ffmpeg::FramePtr(av_frame_clone(&firstFrame));
        if (!frame) return Result::failure(::media::ErrorInfo::allocationFailed(
            "RTP prepared tile reference"));
        if (auto valid = MediaVideoFrameContractValidator::validate(
                *frame, target, "RTP prepared tile"); !valid)
            return Result::failure(valid.error());
        return Result::success({std::move(frame), inputReadiness});
    }
    if (!plan.filterExecution || !plan.filterExecution->valid() ||
        plan.filterExecution->output.filterDescription != plan.filter.filterName)
        return Result::failure(::media::ErrorInfo::notInitialized(
            "Prepared tile requires its planned filter execution contract"));
    MediaNodeOptions options;
    options.set("filter.pipeline.filter", plan.filter.filterName);
    std::optional<AVRational> frameRate;
    if (const auto* cadence = std::get_if<MediaObservedVideoCadence>(&timing))
        frameRate = AVRational{cadence->rate.num, cadence->rate.den};
    const AVRational timeBase = std::holds_alternative<MediaSourcePresentationTiming>(timing)
        ? firstFrame.time_base : AVRational{1, raw.videoTransport.clockRate};
    auto filter = VideoFilterGraphBuilder::build({&options, &firstFrame,
        timeBase, frameRate,
        {raw.video.sampleAspectRatio.num, raw.video.sampleAspectRatio.den}});
    if (!filter) return Result::failure(filter.error());
    auto producer = MediaVideoSourceProducerAdapter::filter(*filter.value().graph,
        plan.filter.filterName, firstFrame, *plan.decoderReadiness);
    if (!producer) return Result::failure(producer.error());
    if (producer.value().isolation) {
        auto execution = MediaVideoFilterExecutionPlanner::bindOutputEvidence(
            *plan.filterExecution, *producer.value().isolation);
        if (!execution) return Result::failure(execution.error());
        plan.filterExecution = std::move(execution).value();
    }
    if (auto valid = validateMediaVideoFrameReferenceContract(firstFrame, *plan.decoderReadiness); !valid)
        return Result::failure(valid.error());
    if (auto waited = inputReadiness.waitBeforeConsumption(producer.value().producer); !waited)
        return Result::failure(waited.error());
    plan.filterExecution->inputConsumption = MediaVideoFilterInputConsumption::ImmediateSingleOutput;
    auto inputAllocations = MediaFfmpegPayloadReferences::capture(firstFrame, resource);
    if (!inputAllocations) return Result::failure(inputAllocations.error());
    auto tile = ::media::ffmpeg::makeFrame();
    if (!tile) return Result::failure(::media::ErrorInfo::allocationFailed(
        "RTP prepared filtered tile"));
    MediaVideoProducerFailureScope failure(producer.value().producer);
    // The prepared frame is not published to the runtime and has no production
    // lineage. Execute the same negotiated filter implementation used by nodes.
    const int sent = av_buffersrc_add_frame_flags(filter.value().bufferSource,
        &firstFrame, AV_BUFFERSRC_FLAG_KEEP_REF);
    if (sent < 0) return Result::failure(FFmpegGraphError::fromCode(sent,
        "RTP source prepared filter input"));
    const int received = av_buffersink_get_frame(filter.value().bufferSink, tile.get());
    if (received < 0) return Result::failure(FFmpegGraphError::fromCode(received,
        "RTP source prepared filter output"));
    if (auto valid = MediaVideoFrameContractValidator::validate(
            *tile, target, "RTP prepared filtered tile"); !valid)
        return Result::failure(valid.error());
    if (plan.filterExecution->output.allocation == MediaVideoFilterAllocation::IndependentOutputPool &&
        (!tile->hw_frames_ctx || !firstFrame.hw_frames_ctx ||
         tile->hw_frames_ctx->data == firstFrame.hw_frames_ctx->data))
        return Result::failure(::media::ErrorInfo::invalidArgument("Prepared tile aliases its decoder pool"));
    if (plan.filterExecution->output.allocation == MediaVideoFilterAllocation::IndependentOutputPool) {
        auto allocation = readMediaVideoCanvasAllocation(*tile);
        if (!allocation) return Result::failure(allocation.error());
        plan.preparedFilterSurfaceBytes = allocation.value().surfaceBytes;
    }
    if (auto valid = MediaVideoSourceProducerAdapter::validateOutput(*tile, producer.value().producer); !valid)
        return Result::failure(valid.error());
    plan.filterReadiness = producer.value().producer;
    const auto references = mediaVideoFrameProducerMaximumExtendedReferences(*plan.filterReadiness);
    if (references && std::holds_alternative<MediaSourcePresentationTiming>(timing)) {
        auto storage = MediaVideoFrameOwnershipStoragePlanner::plan({
            *references, true, std::holds_alternative<MediaCudaFrameProducerFacts>(*plan.filterReadiness)
                ? MediaVideoFrameReadiness::Kind::CudaEvent : MediaVideoFrameReadiness::Kind::Completed});
        if (!storage) return Result::failure(storage.error());
        plan.filterOwnershipStorage = storage.value();
    }
    if (producer.value().aliasesInput) {
        failure.release();
        return Result::success({std::move(tile), inputReadiness});
    }
    auto readiness = captureMediaVideoFrameReadiness(*tile, resource, *plan.filterReadiness, inputAllocations.value());
    if (!readiness) return Result::failure(readiness.error());
    failure.release();
    return Result::success({std::move(tile), std::move(readiness).value()});
}

} // namespace media::ffmpeg::graph
