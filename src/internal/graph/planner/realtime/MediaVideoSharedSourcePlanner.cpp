#include "internal/graph/planner/realtime/MediaVideoSharedSourcePlanner.h"
#include "internal/graph/planner/MediaVideoFilterExecutionPlanner.h"
#include "internal/graph/planner/capability/MediaVideoSourceIsolationAdapter.h"

namespace media::ffmpeg::graph {
::media::Result<MediaVideoSharedSourcePlan> MediaVideoSharedSourcePlanner::plan(
    const MediaPipelinePlan& pipeline, const MediaInputVideoStreamInfo& source,
    MediaVideoFrameLineageProduct frameProduct)
{
    using Result = ::media::Result<MediaVideoSharedSourcePlan>;
    if (pipeline.selected.decoder.deviceKind() != MediaHardwareDeviceKind::RKMPP)
        return Result::success({MediaVideoSourceAllocation::DecoderOutput, std::nullopt, MediaVideoFilterImplementation::None});
    auto evidence = MediaVideoSourceIsolationAdapter::inspect(pipeline.selected.decoder.deviceKind());
    if (!evidence) return Result::failure(evidence.error());
    auto copy = MediaVideoFilterExecutionPlanner::sourceCopy(source.frameRate,
        source.sampleAspectRatio, std::move(evidence).value(), frameProduct);
    if (!copy) return Result::failure(copy.error());
    if (pipeline.presentationDecoderProduct == MediaVideoDecodeLineageProduct::Ingress) {
        // inspect(RKMPP) admits only the pinned identity scale_rkrga. Each
        // vf_vpp_rkrga input submits one job and async_depth=0 pops it in
        // the same call. Enforce that cardinality at the filter sink too.
        copy.value().inputConsumption = MediaVideoFilterInputConsumption::ImmediateSingleOutput;
        if (!copy.value().valid()) return Result::failure(::media::ErrorInfo::invalidArgument(
            "Shared display ingress requires a synchronous single-output source copy"));
    }
    return Result::success({MediaVideoSourceAllocation::IndependentFilterOutput, std::move(copy).value(), MediaVideoFilterImplementation::Rga});
}
} // namespace media::ffmpeg::graph
