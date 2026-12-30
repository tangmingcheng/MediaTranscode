#include "MediaPreparedGenericInputPlanner.h"
#include "internal/graph/utils/MediaUrlUtils.h"
#include "internal/graph/planner/realtime/MediaVideoDecoderProbe.h"
#include "MediaPacketPresentationSource.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoCanvasAdapter.h"
#include "MediaRealtimeEdgePolicyPlanner.h"
#include "MediaRealtimeRequestClassifier.h"
#include "MediaPresentationVideoPlanner.h"
#include "MediaDemuxPresentationProbe.h"
#include "MediaRealtimeTsInputPlanner.h"
#include <limits>
#include "MediaRealtimeRtpVideoSignalingResolver.h"


namespace media::ffmpeg::graph {

Result<MediaPacketPresentationSource> MediaPacketPresentationSource::prepare(
    const MediaRealtimeRtpTranscodeRequest& request, std::stop_token cancellation)
{
    using Source = Result<MediaPacketPresentationSource>;
    if (!request.input.openTimeoutMs || *request.input.openTimeoutMs <= 0 || request.mediaId.empty())
        return Source::failure(ErrorInfo::invalidArgument("Missing display media identity or open deadline"));
    const bool rtsp = MediaRealtimeRequestClassifier::realtimeUrlInput(request) && isRtspUrl(request.input.url);
    if ((!rtsp && !MediaRealtimeRequestClassifier::unreliablePacketBoundary(request)) ||
        request.parameters.execution.streamSet != MediaTranscodeStreamSet::VideoOnly)
        return Source::failure(ErrorInfo::invalidArgument("Expected a video-only RTSP, RTP or MPEG-TS/UDP source"));
#if !defined(MT_HAVE_DRM_PRESENTATION) && !defined(_WIN32)
    return Source::failure(ErrorInfo::unsupported("No hardware packet display backend in this build"));
#endif
    const MediaPreparationControl control{std::chrono::steady_clock::now() +
        std::chrono::milliseconds(*request.input.openTimeoutMs), cancellation};
    if (auto status = control.check("Packet presentation source"); !status)
        return Source::failure(status.error());
    const auto finish = [&](MediaPreparedRealtimeInput ingress, MediaRealtimeRtpInputNodePlan input,
        MediaInputVideoStreamInfo stream, MediaPreparedInputPayloadEnvelope envelope,
        std::size_t acquiringPackets, std::optional<MediaPreparedRtpStorageReservation> reservation,
        MediaVideoSourcePlan video, std::shared_ptr<MediaPreparedVideoDecoder> decoder,
        MediaPresentationSurface format, std::uint64_t decoderBytes, MediaVideoSourceTiming timing) -> Source {
        if (auto status = envelope.validate(); !status) return Source::failure(status.error());
        if (envelope.maximumPayloadsPerInputCompletion > std::numeric_limits<std::size_t>::max())
            return Source::failure(ErrorInfo::invalidArgument("Packet publication exceeds packet queue address space"));
        MediaGraphQueueParameters queues{};
        queues.metadata = 1; // One stream descriptor.
        queues.packet = static_cast<std::size_t>(envelope.maximumPayloadsPerInputCompletion);
        queues.frame = 1; // Synchronous source isolation consumes one decoded frame per call.
        auto edges = MediaRealtimeEdgePolicyPlanner::plan(queues);
        // Preserve inter-frame dependencies up to isolation. Only the display edge drops stale frames.
        edges.videoPacket = edges.synchronizedPacket;
        MediaRealtimeEdgePolicyPlanner::planSourceFrameHandoffs(edges);
        std::optional<MediaVideoDecodeLineageProduct> decoderProduct;
        if (video.decoderLineagePropagation == MediaVideoLineagePropagation::CodecCopyOpaque) {
            if (!video.decoder.preparedOpaqueRetention)
                return Source::failure(ErrorInfo::notInitialized("Display ingress has no decoder retention bound"));
            decoderProduct = MediaVideoDecodeLineageProduct::Ingress;
        }
        return Source::success({std::move(ingress), std::move(input), *request.input.type,
            std::move(stream), std::move(envelope), acquiringPackets, std::move(reservation),
            std::move(video), decoderProduct, std::move(decoder), format, decoderBytes, timing, queues,
            std::move(edges), MediaRealtimeRequestClassifier::unreliablePacketBoundary(request)});
    };
    if (rtsp) {
        auto probe = MediaDemuxPresentationProbe::prepareRtsp(request, control);
        if (!probe) return Source::failure(probe.error());
        auto& product = probe.value();
        MediaRealtimeRtpTranscodePlanningDraft draft;
        MediaRealtimeInputPlanner::applyNodePlans(request, nullptr, draft);
        draft.input.selectedDemuxVideoStream = product.input.streams.video.streamIndex;
        const auto count = product.input.prepared.genericPreparationSession()->replay.size();
        auto envelope = MediaPreparedGenericInputPlanner::videoPayload(
            product.maximumPacketBytes, "prepared-video-surface-payload-limit");
        return finish(std::move(product.input.prepared), std::move(draft.input),
            std::move(product.input.streams.video), std::move(envelope), count, std::nullopt,
            std::move(product.video), std::move(product.decoder), product.surface,
            product.decoderSurfaceBytes, product.timing);
    }
    if (MediaRealtimeRequestClassifier::mpegTsUdpInput(request)) {
        auto probe = MediaDemuxPresentationProbe::prepareMpegTs(request, control);
        if (!probe) return Source::failure(probe.error());
        auto& ts = probe.value();
        auto products = MediaRealtimeTsInputPlanner::plan(request, *ts.input.selectedTsProgram,
            ts.maximumPacketBytes, std::nullopt);
        if (!products) return Source::failure(products.error());
        MediaRealtimeRtpTranscodePlanningDraft draft;
        MediaRealtimeInputPlanner::applyNodePlans(request, nullptr, draft);
        draft.input.mpegTs = std::move(products.value().demux);
        return finish(std::move(ts.input.prepared), std::move(draft.input), std::move(ts.input.streams.video),
            std::move(products.value().payload), products.value().retention.video.maximumUnits, std::nullopt,
            std::move(ts.video), std::move(ts.decoder), ts.surface, ts.decoderSurfaceBytes, ts.timing);
    }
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
    auto selected = MediaPresentationVideoPlanner::select(raw.video, timing, MediaPacketIngressEvidence::TransportRead);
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
    const auto& reorder = inputs.value().videoProbeReorder;
    constexpr auto input = MediaSourcePreparationInput::RawDatagrams;
    auto reserved = MediaRtpDecoderPreparation::reserve(raw, video, std::move(decoder),
        maximum.value(), reorder, input, MediaStandalonePreparationStorage{});
    if (!reserved) return Source::failure(reserved.error());
    std::optional<MediaRtpSourceDecoderProbeOwner> owner(std::move(reserved).value());
    const auto policy = std::holds_alternative<MediaH264SignalingFacts>(signaling.facts)
        ? MediaRtpVideoPacketizationPolicy::H264NonInterleaved
        : MediaRtpVideoPacketizationPolicy::HevcNonInterleavedNoDonl;
    std::optional<MediaRtpSourceFirstFrameEvidence> first;
    MediaGraphDiagnosticSampler samples(MediaGraphDiagnosticLevel::State);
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
            const auto sample = samples.sample(bool(evidence.firstFrame));
            if (sample.shouldLog) {
                mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                    "rtp_display_probe attempt=" + std::to_string(sample.sequence) +
                    " snapshot_datagrams=" + std::to_string(evidence.inspectedDatagrams) +
                    " discontinuities=" + std::to_string(evidence.discontinuities) +
                    " skipped_before_key=" + std::to_string(evidence.skippedBeforeRandomAccess) +
                    " key_timestamp=" + (evidence.firstRandomAccessTimestamp
                        ? std::to_string(*evidence.firstRandomAccessTimestamp) : "none") +
                    " submitted_units=" + std::to_string(evidence.submittedAccessUnits) +
                    " prefix_drain_accepted=" + std::to_string(evidence.prefixDrainAccepted) +
                    " first_frame=" + std::to_string(bool(evidence.firstFrame)) +
                    " detail=" + evidence.insufficiency);
            }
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
    if (auto status = MediaRealtimeInputPlanner::planRtpDecoderDelivery(draft.input, raw.video.frameRate); !status)
        return Source::failure(status.error());
    if (auto status = MediaPreparedRtpIngressPlanner::bind(view.videoIngress, *draft.input.rtpTransport); !status)
        return Source::failure(status.error());
    if (auto status = raw.videoAccessUnitEnvelope.validate(); !status) return Source::failure(status.error());
    auto storage = MediaPreparedRtpInputStoragePlanner::plan(raw, &view.videoIngress, nullptr,
        &view.video, nullptr);
    if (!storage) return Source::failure(storage.error());
    auto released = std::move(sealed).value().release();
    if (!released) return Source::failure(released.error());
    return finish(std::move(released.value().video), std::move(draft.input), std::move(raw.video),
        std::move(storage.value().payload), 0, std::move(storage.value().preparation),
        std::move(video), std::move(replay).value(), format.value(), allocation.value().surfaceBytes, timing);
}

} // namespace media::ffmpeg::graph
