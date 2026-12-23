#include "MediaRtpDecoderPreparation.h"
#include "internal/graph/planner/capability/MediaDecoderOpaqueRetentionAdapter.h"
#include "internal/graph/builder/codec/MediaVideoDecoderPlanOptionCodec.h"
#include "internal/graph/nodes/input/MediaRawRtpStreamDescriptorFactory.h"
#include "internal/graph/planner/capability/MediaDecoderInputRetentionAdapter.h"
#include "internal/graph/planner/capability/MediaVideoSourceProducerAdapter.h"

namespace media::ffmpeg::graph {

Result<MediaOpenedRtpDecoder> MediaRtpDecoderPreparation::open(
    const MediaRealtimeRawInputPlan& raw, const MediaVideoSourcePlan& candidate,
    AVBufferRef* device, const MediaPreparationControl& control)
{
    using Opened = Result<MediaOpenedRtpDecoder>;
    auto descriptor = MediaRawRtpStreamDescriptorFactory::create(raw.videoDepacketizer);
    if (!descriptor) return Opened::failure(descriptor.error());
    const auto* snapshot = descriptor.value()->inputStreamSnapshot(raw.video.streamIndex);
    if (!snapshot || !candidate.decoder.outputFrame)
        return Opened::failure(::media::ErrorInfo::notInitialized(
            "Video decoder requires its prepared RTP stream descriptor"));
    auto parameters = snapshot->cloneCodecParameters();
    if (!parameters) return Opened::failure(parameters.error());
    auto options = MediaVideoDecoderPlanOptionCodec::encode(candidate.decoder, std::nullopt);
    if (!options) return Opened::failure(options.error());
    auto decoded = CodecResolverDecoderContextBuilder::build({
        parameters.value().get(), snapshot->time, &options.value(), device, candidate.decoderLineagePropagation, control});
    if (!decoded) return Opened::failure(decoded.error());
    return Opened::success({std::move(descriptor).value(), std::move(parameters).value(), std::move(decoded).value()});
}

Status MediaRtpDecoderPreparation::readRetention(const CodecResolverDecoderContextBuildResult& decoder,
    MediaVideoSourcePlan& candidate, const MediaVideoSourceTiming& timing)
{
    auto retention = MediaDecoderInputRetentionAdapter::readAfterOpen(
        *decoder.context, candidate.decoder.hwaccelName);
    if (!retention) return Status::failure(::media::ErrorInfo::unsupported(
        "RTP prepared decoder has no authoritative packet retention"));
    candidate.decoder.preparedInputRetention = *retention;
    if (std::holds_alternative<MediaSourcePresentationTiming>(timing)) {
        auto opaque = MediaDecoderOpaqueRetentionAdapter::readAfterOpen(*decoder.context, candidate.decoder.hwaccelName);
        if (!opaque) return Status::failure(::media::ErrorInfo::unsupported(
            "RTP decoder has no authoritative opaque retention contract"));
        candidate.decoder.preparedOpaqueRetention = *opaque;
    }
    return Status::success();
}

Result<MediaRtpSourceDecoderProbeOwner> MediaRtpDecoderPreparation::reserve(
    const MediaRealtimeRawInputPlan& raw, const MediaVideoSourcePlan& candidate,
    CodecResolverDecoderContextBuildResult decoder, std::size_t maximumDatagram,
    const MediaRtpReorderConfig& reorder, MediaSourcePreparationInput input,
    const MediaPreparationStorageScope& scope)
{
    using Owner = Result<MediaRtpSourceDecoderProbeOwner>;
    if (!candidate.decoder.outputFrame || !candidate.decoder.preparedInputRetention)
        return Owner::failure(ErrorInfo::notInitialized("Missing decoder allocation or retention facts"));
    auto storage = MediaSourcePreparationStoragePlanner::plan(maximumDatagram,
        reorder, raw.videoDepacketizer, raw.videoAccessUnitEnvelope, *candidate.decoder.preparedInputRetention,
        decoder, *candidate.decoder.outputFrame, input);
    if (!storage) return Owner::failure(storage.error());
    auto budget = MediaPreparationStorageBudget::create(storage.value().maximumBytes, scope, MediaStorageReleaseUnobserved{});
    if (!budget) return Owner::failure(budget.error());
    auto reserved = budget.value()->reserve(storage.value().maximumBytes, MediaStorageAdmission::RequiredAllocation);
    if (!reserved) return Owner::failure(reserved.error());
    return Owner::success(MediaRtpSourceDecoderProbeOwner(std::move(reserved).value(), std::move(decoder)));
}

Status MediaRtpDecoderPreparation::inspect(const MediaRtpSourceFirstFrameEvidence& evidence,
    MediaVideoSourcePlan& candidate, const MediaVideoSourceTiming& timing)
{
    if (!evidence.firstFrame || !candidate.decoder.outputFrame)
        return Status::failure(ErrorInfo::notInitialized("Missing first frame or planned decoder output"));
    auto allocation = MediaDecoderOutputAllocationAdapter::inspect(evidence.decoder.runtimeFacts,
        evidence.firstFrame->hw_frames_ctx, *candidate.decoder.outputFrame);
    if (!allocation) return Status::failure(allocation.error());
    candidate.decoderOutputAllocation = std::move(allocation).value();
    if (!candidate.decoderOutputAllocation || candidate.transferDirection != MediaHardwareTransferDirection::None)
        return Status::failure(::media::ErrorInfo::unsupported("RTP source lacks authoritative decoder readiness and direct transfer facts"));
    auto producer = MediaVideoSourceProducerAdapter::decoder(
        *candidate.decoderOutputAllocation, *evidence.firstFrame);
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
