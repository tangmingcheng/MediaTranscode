#include "internal/graph/planner/realtime/MediaVideoDecoderProbe.h"
#include "MediaRtpPresentationSource.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoCanvasAdapter.h"
#include "MediaRealtimeEdgePolicyPlanner.h"
#include "MediaRealtimeRequestClassifier.h"
#include "MediaPresentationVideoPlanner.h"
#include <limits>
#include "MediaRealtimeRtpVideoSignalingResolver.h"


namespace media::ffmpeg::graph {

Result<MediaRtpPresentationSource> MediaRtpPresentationSource::prepare(
    const MediaRealtimeRtpTranscodeRequest& request, std::stop_token cancellation)
{
    using Source = Result<MediaRtpPresentationSource>;
    if (!request.input.openTimeoutMs || *request.input.openTimeoutMs <= 0 || request.mediaId.empty())
        return Source::failure(ErrorInfo::invalidArgument("Missing RTP media identity or open deadline"));
    if (request.input.type != RealtimeInputType::RtpPort ||
        request.parameters.execution.streamSet != MediaTranscodeStreamSet::VideoOnly)
        return Source::failure(ErrorInfo::invalidArgument("Expected a video-only RTP source"));
#ifndef MT_HAVE_DRM_PRESENTATION
    return Source::failure(ErrorInfo::unsupported("No hardware RTP display backend in this build"));
#endif
    const MediaPreparationControl control{std::chrono::steady_clock::now() +
        std::chrono::milliseconds(*request.input.openTimeoutMs), cancellation};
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
    const auto timing = observed.value().timing;
    auto selected = MediaPresentationVideoPlanner::select(raw.video, timing);
    if (!selected) return Source::failure(selected.error());
    auto& video = selected.value().video;
    auto opened = MediaRtpDecoderPreparation::open(raw, video, nullptr, control);
    if (!opened) return Source::failure(opened.error());
    auto& [descriptor, parameters, decoder] = opened.value();
    const auto* snapshot = descriptor->inputStreamSnapshot(raw.video.streamIndex);
    if (auto status = MediaVideoDecoderProbe::readRetention(decoder, video, timing); !status)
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
    std::optional<MediaRtpSourceFirstFrameEvidence> first;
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
                if (auto status = MediaVideoDecoderProbe::inspect(evidence.decoder, evidence.firstFrame.get(), video, timing); !status)
                    return Source::failure(status.error());
                first.emplace(std::move(evidence));
                break;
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
    // Release the ingress snapshot before probing the filter or sealing reception.
    auto allocation = readMediaVideoCanvasAllocation(*first->firstFrame);
    if (!allocation) return Source::failure(allocation.error());
    auto format = MediaPresentationVideoPlanner::verifySurface(video, *first->firstFrame, raw.video,
        {1, raw.videoTransport.clockRate}, selected.value().target, timing);
    if (!format) return Source::failure(format.error());
    auto replay = MediaRtpSourceFirstFrameProbe::prepareReplay(std::move(*first), *snapshot, video, control);
    if (!replay) return Source::failure(replay.error());
    auto sealed = std::move(source.capture).seal();
    if (!sealed) return Source::failure(sealed.error());
    auto resources = sealed.value().resources();
    if (!resources) return Source::failure(resources.error());
    const auto& view = resources.value();
    if (view.audio || view.audioIngress)
        return Source::failure(ErrorInfo::invalidArgument("Unexpected audio on video-only presentation input"));
    MediaRealtimeRtpTranscodePlanningDraft draft;
    MediaRealtimeInputPlanner::applyNodePlans(bound, &raw, draft);
    if (!draft.input.rtpTransport || draft.isolatedAudioInput)
        return Source::failure(ErrorInfo::notInitialized("Missing video-only RTP transport contract"));
    draft.input.requiresPreparedInput = true;
    if (auto status = MediaPreparedRtpIngressPlanner::bind(view.videoIngress, *draft.input.rtpTransport); !status)
        return Source::failure(status.error());
    auto storage = MediaPreparedRtpInputStoragePlanner::plan(raw, &view.videoIngress, nullptr,
        &view.video, nullptr);
    if (!storage) return Source::failure(storage.error());
    const auto& envelope = raw.videoAccessUnitEnvelope;
    if (auto status = envelope.validate(); !status) return Source::failure(status.error());
    if (envelope.maximumAccessUnitsPerPush > std::numeric_limits<std::size_t>::max())
        return Source::failure(ErrorInfo::invalidArgument("RTP publication exceeds packet queue address space"));
    MediaGraphQueueParameters queues{};
    queues.metadata = 1; // One stream descriptor.
    queues.packet = static_cast<std::size_t>(envelope.maximumAccessUnitsPerPush);
    queues.frame = 1; // Synchronous source isolation consumes one decoded frame per call.
    auto edges = MediaRealtimeEdgePolicyPlanner::plan(queues);
    // Preserve inter-frame dependencies up to isolation. Only the display edge drops stale frames.
    edges.videoPacket = edges.synchronizedPacket;
    MediaRealtimeEdgePolicyPlanner::planSourceFrameHandoffs(edges);
    auto released = std::move(sealed).value().release();
    if (!released) return Source::failure(released.error());
    return Source::success({std::move(released.value().video), std::move(draft.input),
        std::move(storage).value(), std::move(raw), std::move(video),
        std::move(replay).value(), format.value(), allocation.value().surfaceBytes,
        timing, queues, std::move(edges),
        MediaRealtimeRequestClassifier::unreliablePacketBoundary(request)});
}

} // namespace media::ffmpeg::graph
