#include "MediaRtpDecoderPreparation.h"
#include "internal/graph/builder/codec/MediaVideoDecoderPlanOptionCodec.h"
#include "internal/graph/nodes/input/MediaRawRtpStreamDescriptorFactory.h"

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

} // namespace media::ffmpeg::graph
