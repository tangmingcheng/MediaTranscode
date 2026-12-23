#include "MediaRtpPresentationSource.h"
#include "MediaRealtimeRtpVideoSignalingResolver.h"
#include "internal/graph/planner/capability/MediaVideoCapabilityScanner.h"

#include <algorithm>

namespace media::ffmpeg::graph {

Result<MediaRtpPresentationSource> MediaRtpPresentationSource::prepare(
    const MediaRealtimeRtpTranscodeRequest& request, MediaHardwareDeviceKind device,
    const MediaPreparationControl& control)
{
    using Source = Result<MediaRtpPresentationSource>;
    if (request.input.type != RealtimeInputType::RtpPort ||
        request.parameters.execution.streamSet != MediaTranscodeStreamSet::VideoOnly)
        return Source::failure(ErrorInfo::invalidArgument("Expected a video-only RTP source"));
    if (auto status = control.check("RTP presentation source"); !status)
        return Source::failure(status.error());
    auto prepared = MediaStandaloneRtpVideoSource::begin(request.input,
        *request.parameters.execution.streamSet, control);
    if (!prepared) return Source::failure(prepared.error());
    auto& source = prepared.value();
    auto observed = source.capture.observation();
    if (!observed) return Source::failure(observed.error());
    const auto& signaling = observed.value().signaling;
    auto resolved = MediaRealtimeRtpVideoSignalingResolver::resolve(request.input.videoRtp,
        source.detected ? &*source.detected : nullptr);
    if (!resolved) return Source::failure(resolved.error());
    auto bound = request;
    bound.input.videoRtp.fmtp = resolved.value().fmtp;
    auto transport = MediaRealtimeInputPlanner::planRawRtp(bound, nullptr);
    if (!transport) return Source::failure(transport.error());
    auto& raw = transport.value();
    raw.video = std::move(source.video);
    const MediaSize size{raw.video.width, raw.video.height};
    auto target = MediaVideoCapabilityScanner::hardwareFrameTarget(device, size);
    if (!target) return Source::failure(target.error());
    const auto& timing = observed.value().timing;
    auto ranked = MediaPipelinePlanner::planVideoSourceCandidates(raw.video,
        {size, size, timing, true, raw.video.frameRate}, target.value());
    if (!ranked) return Source::failure(ranked.error());
    auto selected = std::find_if(ranked.value().begin(), ranked.value().end(),
        [](const auto& plan) { return plan.available && plan.allHardware &&
            plan.transferDirection == MediaHardwareTransferDirection::None; });
    if (selected == ranked.value().end())
        return Source::failure(ErrorInfo::unsupported("No direct hardware RTP presentation candidate"));
    auto& video = *selected;
    auto opened = MediaRtpDecoderPreparation::open(raw, video, nullptr, control);
    if (!opened) return Source::failure(opened.error());
    auto& [descriptor, parameters, decoder] = opened.value();
    const auto* snapshot = descriptor->inputStreamSnapshot(raw.video.streamIndex);
    if (auto status = MediaRtpDecoderPreparation::readRetention(decoder, video, timing); !status)
        return Source::failure(status.error());
    auto inputs = source.capture.resources();
    if (!inputs) return Source::failure(inputs.error());
    const auto& ingress = inputs.value().video;
    auto maximum = ingress.rawRtpMaximumDatagramBytes();
    if (!maximum) return Source::failure(maximum.error());
    const MediaRtpReorderConfig reorder{raw.videoTransport.reorderWindowPackets,
        std::chrono::milliseconds(raw.videoTransport.maximumReorderDelayMs), raw.videoTransport.payloadType};
    constexpr auto input = MediaSourcePreparationInput::RawDatagrams;
    auto reserved = MediaRtpDecoderPreparation::reserve(raw, video, std::move(decoder),
        maximum.value(), reorder, input, MediaStandalonePreparationStorage{});
    if (!reserved) return Source::failure(reserved.error());
    std::optional<MediaRtpSourceDecoderProbeOwner> owner(std::move(reserved).value());
    const auto policy = std::holds_alternative<MediaH264SignalingFacts>(signaling.facts)
        ? MediaRtpVideoPacketizationPolicy::H264NonInterleaved
        : MediaRtpVideoPacketizationPolicy::HevcNonInterleavedNoDonl;
    for (;;) {
        std::uint64_t frontier;
        {
            auto lease = ingress.acquireRawRtpProbeLease();
            if (!lease) return Source::failure(lease.error());
            frontier = lease.value().ingressFrontier();
            auto probed = MediaRtpSourceFirstFrameProbe::probe(lease.value(), {
                MediaFirstFrameProbeGoal{}, signaling, *parameters, video, policy,
                raw.videoDepacketizer, reorder, raw.videoAccessUnitEnvelope, maximum.value(),
                {1, raw.videoTransport.clockRate}, raw.video.sampleAspectRatio,
                control.deadline, control.cancellation, input}, std::move(*owner));
            if (!probed) return Source::failure(probed.error());
            auto& evidence = probed.value();
            if (evidence.disposition == MediaRtpSourceFirstFrameDisposition::FirstFrame) {
                if (auto status = MediaRtpDecoderPreparation::inspect(evidence, video, timing); !status)
                    return Source::failure(status.error());
                return Source::success({std::move(source.capture), std::move(raw), std::move(video),
                    std::move(descriptor), std::move(evidence)});
            }
            // The probe skips every AU before the first random-access point.
            // Until then no codec call has consumed the snapshot. Keep the
            // unopened prefix out of the replay path and retain its reservation.
            if (evidence.firstRandomAccessTimestamp) {
                if (auto status = MediaRtpSourceFirstFrameProbe::restartDecoder(
                        evidence, *snapshot, video, control); !status)
                    return Source::failure(status.error());
            }
            owner.emplace(std::move(evidence.storage), std::move(evidence.decoder));
        }
        if (auto status = source.capture.waitForVideoData(frontier, control.cancellation); !status)
            return Source::failure(status.error());
    }
}

} // namespace media::ffmpeg::graph
