#include "MediaVideoDecoderProbe.h"
#include "internal/graph/nodes/video/MediaVideoFrameContractValidator.h"
#include "internal/graph/planner/capability/MediaDecoderOpaqueRetentionAdapter.h"
#include "internal/graph/planner/capability/MediaDecoderInputRetentionAdapter.h"
#include "internal/graph/planner/capability/MediaVideoSourceProducerAdapter.h"

extern "C" {
#include <libavutil/hwcontext.h>
}

namespace media::ffmpeg::graph {

Status MediaVideoDecoderProbe::readRetention(const CodecResolverDecoderContextBuildResult& decoder,
    MediaVideoSourcePlan& candidate, const MediaVideoSourceTiming& timing)
{
    auto retention = MediaDecoderInputRetentionAdapter::readAfterOpen(
        *decoder.context, candidate.decoder.hwaccelName);
    if (!retention) return Status::failure(::media::ErrorInfo::unsupported(
        "Video prepared decoder has no authoritative packet retention"));
    candidate.decoder.preparedInputRetention = *retention;
    if (std::holds_alternative<MediaSourcePresentationTiming>(timing) ||
        candidate.decoderLineagePropagation == MediaVideoLineagePropagation::CodecCopyOpaque) {
        auto opaque = MediaDecoderOpaqueRetentionAdapter::readAfterOpen(*decoder.context, candidate.decoder.hwaccelName);
        if (!opaque) return Status::failure(::media::ErrorInfo::unsupported(
            "Video decoder has no authoritative opaque retention contract"));
        candidate.decoder.preparedOpaqueRetention = *opaque;
    }
    return Status::success();
}

Status MediaVideoDecoderProbe::validateFirstFrame(const MediaVideoSourcePlan& source, MediaRational sampleAspectRatio,
    const CodecResolverDecoderContextBuildResult& decoder, const AVFrame& frame)
{
    if (!source.decoder.outputFrame) return Status::failure(ErrorInfo::notInitialized("Missing decoder output contract"));
    if ((frame.flags & AV_FRAME_FLAG_CORRUPT) || frame.decode_error_flags) return ::media::Status::failure(
        ::media::ErrorInfo::invalidArgument("Video first-frame decoder reported damaged media"));
    auto validated = MediaVideoFrameContractValidator::validate(
        frame, *source.decoder.outputFrame, "Video first-frame evidence");
    if (!validated) return ::media::Status::failure(validated.error());
    if (frame.hw_frames_ctx || source.decoder.outputFrame->requiresHardwareFramesContext) {
        auto frames = MediaVideoFrameContractValidator::validateHardwareFrames(
            frame.hw_frames_ctx, *source.decoder.outputFrame, "Video first-frame evidence");
        if (!frames) return frames;
    }
    if (frame.sample_aspect_ratio.num <= 0 || frame.sample_aspect_ratio.den <= 0 ||
        av_cmp_q(frame.sample_aspect_ratio, {sampleAspectRatio.num, sampleAspectRatio.den}) != 0 ||
        (source.decoder.effectiveColorRange &&
         frame.color_range != source.decoder.effectiveColorRange->range)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Video first-frame SAR or color differs from prepared source facts"));
    }
    if (decoder.hardwareDevice) {
        const auto* frames = frame.hw_frames_ctx
            ? reinterpret_cast<const AVHWFramesContext*>(frame.hw_frames_ctx->data) : nullptr;
        if (!frames || !frames->device_ref ||
            frames->device_ref->data != decoder.hardwareDevice->data) {
            return ::media::Status::failure(::media::ErrorInfo::hardwareUnavailable(
                "Video first-frame device differs from the opened decoder device"));
        }
    }
    return ::media::Status::success();
}

Status MediaVideoDecoderProbe::inspect(const CodecResolverDecoderContextBuildResult& decoder, const AVFrame* firstFrame,
    MediaVideoSourcePlan& candidate, const MediaVideoSourceTiming& timing)
{
    if (!firstFrame || !candidate.decoder.outputFrame)
        return Status::failure(ErrorInfo::notInitialized("Missing first frame or planned decoder output"));
    auto allocation = MediaDecoderOutputAllocationAdapter::inspect(decoder.runtimeFacts,
        firstFrame->hw_frames_ctx, *candidate.decoder.outputFrame);
    if (!allocation) return Status::failure(allocation.error());
    candidate.decoderOutputAllocation = std::move(allocation).value();
    if (!candidate.decoderOutputAllocation || candidate.transferDirection != MediaHardwareTransferDirection::None)
        return Status::failure(::media::ErrorInfo::unsupported("Video source lacks authoritative decoder readiness and direct transfer facts"));
    auto producer = MediaVideoSourceProducerAdapter::decoder(
        *candidate.decoderOutputAllocation, *firstFrame);
    if (!producer) return Status::failure(producer.error());
    if (std::holds_alternative<MediaSourcePresentationTiming>(timing)) {
        const auto references = mediaVideoFrameProducerMaximumExtendedReferences(producer.value());
        if (!references) return Status::failure(ErrorInfo::unsupported("Missing decoder reference bound"));
        auto storage = MediaVideoFrameOwnershipStoragePlanner::plan({
            *references, true,
            std::holds_alternative<MediaCudaFrameProducerFacts>(producer.value())
                ? MediaVideoFrameReadiness::Kind::CudaEvent : MediaVideoFrameReadiness::Kind::Completed});
        if (!storage) return Status::failure(storage.error());
        candidate.decoderOwnershipStorage = storage.value();
    }
    candidate.decoderReadiness = producer.value();
    return Status::success();
}

} // namespace media::ffmpeg::graph
