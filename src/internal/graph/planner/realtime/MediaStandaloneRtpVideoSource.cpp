#include "MediaStandaloneRtpVideoSource.h"
#include "MediaRealtimeInputPlanner.h"
#include "MediaRealtimeRtpCodecDescriptor.h"
#include "MediaRealtimeRtpVideoSignalingResolver.h"
#include "internal/graph/nodes/input/MediaRawRtpStreamDescriptorFactory.h"
#include "internal/graph/utils/MediaCodecNameUtils.h"

namespace media::ffmpeg::graph {

Result<MediaStandaloneRtpVideoSource> MediaStandaloneRtpVideoSource::begin(
    const MediaRealtimeInputConfig& source, MediaTranscodeStreamSet streams,
    const MediaPreparationControl& control)
{
    using Source = Result<MediaStandaloneRtpVideoSource>;
    auto capturing = MediaRtpSourcePreflight::begin(source, streams, control.deadline,
        control.cancellation, MediaStandalonePreparationStorage{},
        MediaRtpVideoPreparationIntent::CanonicalIntervals);
    if (!capturing) return Source::failure(capturing.error());
    auto observed = capturing.value().observation();
    if (!observed) return Source::failure(observed.error());
    const auto* cadence = std::get_if<MediaObservedVideoCadence>(&observed.value().timing);
    if (!cadence || cadence->rate.num <= 0 || cadence->rate.den <= 0)
        return Source::failure(ErrorInfo::notInitialized(
            "Standalone RTP planning requires observed canonical cadence"));
    std::optional<MediaDetectedRtpVideoSignaling> facts;
    if (!source.videoRtp.fmtp) facts.emplace(std::move(observed.value().signaling));
    auto signaling = MediaRealtimeRtpVideoSignalingResolver::resolve(
        source.videoRtp, facts ? &*facts : nullptr);
    if (!signaling) return Source::failure(signaling.error());
    MediaInputVideoStreamInfo input;
    input.streamIndex = MediaRealtimeRawInputPlan::VideoStreamIndex;
    input.codecName = canonicalCodecName(source.videoRtp.codecName);
    input.width = signaling.value().codedSize.width;
    input.height = signaling.value().codedSize.height;
    input.frameRate = cadence->rate;
    input.sampleAspectRatio = signaling.value().sampleAspectRatio;
    auto sourceRequest = source.videoRtp;
    sourceRequest.fmtp = signaling.value().fmtp;
    auto descriptor = MediaRealtimeRtpCodecRegistry::describe(MediaStreamKind::Video, sourceRequest);
    if (!descriptor) return Source::failure(descriptor.error());
    auto config = MediaRealtimeRtpCodecRegistry::planDepacketizerConfig(
        MediaStreamKind::Video, sourceRequest, descriptor.value());
    if (!config) return Source::failure(config.error());
    auto snapshot = MediaRawRtpStreamDescriptorFactory::create(config.value());
    if (!snapshot) return Source::failure(snapshot.error());
    const auto* stream = snapshot.value()->inputStreamSnapshot(input.streamIndex);
    if (!stream) return Source::failure(
        ::media::ErrorInfo::notInitialized("raw RTP video descriptor has no stream snapshot"));
    auto parameters = stream->cloneCodecParameters();
    if (!parameters) return Source::failure(parameters.error());
    input.sourceColorRange = parameters.value()->color_range;
    return Source::success({std::move(capturing).value(), std::move(input), std::move(facts)});
}

} // namespace media::ffmpeg::graph
