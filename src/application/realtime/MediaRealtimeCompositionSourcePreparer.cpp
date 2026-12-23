#include "internal/graph/planner/realtime/MediaVideoDecoderProbe.h"
#include "internal/graph/planner/realtime/MediaRtpDecoderPreparation.h"
#include "internal/graph/planner/realtime/MediaRtpSourceProbeGoalPlanner.h"
#include <new>
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "application/realtime/MediaRealtimeCompositionSourcePreparer.h"

#include "internal/graph/planner/realtime/MediaPreparedVideoSurface.h"
#include "internal/graph/runtime/session/MediaPreparedRtpSourceSession.h"

namespace media::ffmpeg::graph {

::media::Result<MediaRealtimeCompositionPreparedSourceVideo>
MediaRealtimeCompositionSourcePreparer::prepare(
    MediaRealtimeCompositionCapturedSource& captured,
    const MediaRealtimeCompositionSourceFacts& facts, MediaVideoSourcePlan candidate,
    const MediaHardwareDescriptor& target, AVBufferRef* device,
    std::stop_token cancellation, const MediaSharedPreparationStorage& storageScope) try
{
    using Result = ::media::Result<MediaRealtimeCompositionPreparedSourceVideo>;
    const auto& raw = facts.raw;
    if (!captured.masterClock || !storageScope.root || !captured.session) return Result::failure(::media::ErrorInfo::notInitialized(
        "Composition source has no installed protocol session, preparation clock or storage owner"));
    const MediaPreparationControl control{captured.deadline, cancellation};
    if (auto status = captured.capture.validateContinuousPreparation(captured.session); !status)
        return Result::failure(status.error());
    if (auto status = control.check("composition decoder preparation"); !status)
        return Result::failure(status.error());
    auto resources = captured.capture.resources();
    if (!resources) return Result::failure(resources.error());
    auto opened = MediaRtpDecoderPreparation::open(raw, candidate, device, control);
    if (!opened) return Result::failure(opened.error());
    auto& [descriptor, parameters, decoder] = opened.value();
    const auto* snapshot = descriptor->inputStreamSnapshot(raw.video.streamIndex);
    if (auto status = captured.capture.validateContinuousPreparation(captured.session); !status)
        return Result::failure(status.error());
    if (auto status = control.check("composition decoder open"); !status)
        return Result::failure(status.error());
    if (auto status = MediaVideoDecoderProbe::readRetention(decoder, candidate, facts.timing); !status)
        return Result::failure(status.error());
    if (captured.decoderContract) {
        if (!captured.decoderContract->matches(candidate))
            return Result::failure(::media::ErrorInfo::unsupported(
                "Source candidate differs from the installed continuous admission facts"));
    } else {
        // Publish only after every retained fact has been admitted and copied.
        // Later probe/filter failure preserves this original commitment.
        auto contract = MediaRealtimeCompositionDecoderContract::create(candidate, storageScope.root);
        if (!contract) return Result::failure(contract.error());
        captured.decoderContract = std::move(contract).value();
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
            MediaGraphDiagnosticPhase::PlannerCapability,
            "composition_decoder_contract_bound source=" + facts.request.mediaId +
            " decoder=" + candidate.decoder.ffmpegName);
    }
    auto maximumDatagram = resources.value().video.rawRtpMaximumDatagramBytes();
    if (!maximumDatagram) return Result::failure(maximumDatagram.error());
    const MediaRtpReorderConfig reorder{raw.videoTransport.reorderWindowPackets,
        std::chrono::milliseconds(raw.videoTransport.maximumReorderDelayMs),
        raw.videoTransport.payloadType};
    auto prepared = MediaRtpDecoderPreparation::reserve(raw, candidate, std::move(decoder),
        maximumDatagram.value(), reorder, MediaSourcePreparationInput::CompletedAccessUnits, storageScope);
    if (!prepared) return Result::failure(prepared.error());
    std::optional<MediaRtpSourceDecoderProbeOwner> owner;
    owner.emplace(std::move(prepared).value());
    for (;;) {
        std::uint64_t frontier = 0;
        std::optional<MediaRtpSourceFirstFrameEvidence> evidence;
        {
            auto snapshot = captured.session->probeSnapshot();
            if (!snapshot) return Result::failure(snapshot.error());
            frontier = snapshot.value().revision;
            if (snapshot.value().packets.empty()) {
                if (auto waited = captured.session->waitForAccessUnits(frontier, captured.deadline, cancellation); !waited)
                    return Result::failure(waited.error());
                continue;
            }
            auto goal = MediaRtpSourceProbeGoalPlanner::plan(facts.timing,
                captured.session->plan().video.binder.videoTiming, snapshot.value().packets, storageScope.root);
            if (!goal) return Result::failure(goal.error());
            const auto policy = std::holds_alternative<MediaH264SignalingFacts>(
                captured.observation.signaling.facts)
                ? MediaRtpVideoPacketizationPolicy::H264NonInterleaved
                : MediaRtpVideoPacketizationPolicy::HevcNonInterleavedNoDonl;
            auto probed = MediaRtpSourceFirstFrameProbe::probe(snapshot.value().packets, {
                std::move(goal).value(), captured.observation.signaling, *parameters, candidate,
                policy, raw.videoDepacketizer, reorder, raw.videoAccessUnitEnvelope,
                maximumDatagram.value(), {1, raw.videoTransport.clockRate},
                raw.video.sampleAspectRatio, captured.deadline, cancellation,
                MediaSourcePreparationInput::CompletedAccessUnits},
                std::move(*owner));
            if (!probed) return Result::failure(probed.error());
            evidence.emplace(std::move(probed).value());
        }
        if (evidence->disposition == MediaRtpSourceFirstFrameDisposition::FirstFrame) {
            if (auto status = MediaVideoDecoderProbe::inspect(evidence->decoder, evidence->firstFrame.get(), candidate, facts.timing); !status)
                return Result::failure(status.error());
            auto tile = MediaPreparedVideoSurface::prepare(candidate, *evidence->firstFrame,
                captured.session->videoReferenceResource(), raw.video,
                {1, raw.videoTransport.clockRate}, target, facts.timing);
            if (!tile) return Result::failure(tile.error());
            return Result::success({std::move(candidate), std::move(descriptor), std::move(*evidence),
                std::move(tile.value().frame), std::move(tile.value().readiness)});
        }
        if (auto restarted = MediaRtpSourceFirstFrameProbe::restartDecoder(
                *evidence, *snapshot, candidate, {captured.deadline, cancellation}); !restarted)
            return Result::failure(restarted.error());
        owner.reset();
        owner.emplace(std::move(evidence->storage), std::move(evidence->decoder));
        evidence.reset();
        if (auto waited = captured.session->waitForAccessUnits(frontier, captured.deadline, cancellation); !waited)
            return Result::failure(waited.error());
    }
} catch (const std::bad_alloc&) {
    return ::media::Result<MediaRealtimeCompositionPreparedSourceVideo>::failure(
        ::media::ErrorInfo::allocationFailed("Composition source candidate preparation allocation failed"));
}

} // namespace media::ffmpeg::graph
