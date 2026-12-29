#include "internal/graph/planner/realtime/MediaOutputReservationStoragePlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncRuntimePlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvOutputRuntimePlanner.h"

#include "internal/graph/planner/avsync/MediaAvSyncPlanValidator.h"
#include "internal/graph/planner/avsync/MediaAvGenerationTransitionPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncPlanningFactsResolver.h"
#include "internal/graph/planner/realtime/MediaAudioCorrectionReachabilityPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeEdgePolicyPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpTranscodePlanner.h"

#include <optional>
#include <utility>
#include <variant>

namespace media::ffmpeg::graph {
::media::Result<MediaRealtimeAvSyncRuntimePlan>
MediaRealtimeAvSyncRuntimePlanner::plan(
    MediaRealtimeRtpTranscodePlanningDraft& outer,
    MediaRealtimeOutputPlanningDraft& output,
    MediaAvSyncPlan synchronization,
    MediaAvSyncPlan outputSynchronization,
    MediaRational outputFrameRate,
    const MediaPreparedRealtimeEmissionSet& preparedEmission)
{
    if (!outer.audioPlan) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "Synchronized runtime planning requires an audio pipeline product"));
    }
    MediaAudioPipelinePlan& audio = *outer.audioPlan;
    if (audio.branchMode != MediaBranchMode::TranscodeFrame &&
        audio.branchMode != MediaBranchMode::CopyPacket) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::unsupported(
                "Synchronized runtime planning requires copy or frame transcode audio"));
    }
    if (outer.videoPlan.branchMode != MediaBranchMode::TranscodeFrame) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::unsupported(
                "Synchronized runtime planning rejects video packet copy"));
    }
    if (!outer.avSyncComponentBounds) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "A/V runtime requires planner-owned component bounds"));
    }
    auto facts = MediaRealtimeAvSyncPlanningFactsResolver::resolve(
        outer, audio, *outer.avSyncComponentBounds,
        outer.isolatedAudioInput ? &*outer.isolatedAudioInput : nullptr,
        output, synchronization);
    if (!facts) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            facts.error());
    }
    if (!facts.value().timing.acknowledgementTimeout ||
        !synchronization.sourceClockMode) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "A/V generation transition timing facts are incomplete"));
    }
    if (auto status = MediaAvSyncPlanValidator::validatePolicy(synchronization); !status)
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(status.error());
    const auto audioServoPolicy = synchronization.audioServo;
    std::optional<MediaAudioCorrectionReachabilityResult> correction;
    if (audio.branchMode == MediaBranchMode::TranscodeFrame) {
        auto selected = MediaAudioCorrectionReachabilityPlanner::plan(
            audioServoPolicy, facts.value().timing);
        if (!selected) {
            return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
                selected.error());
        }
        correction = std::move(selected).value();
        synchronization.audioServo.commandLeadNs = correction->commandLead;
        synchronization.audioServo.compensationWindowNs =
            correction->compensationWindow;
        synchronization.audioServo.frequencyFilterTimeConstantNs =
            correction->frequencyFilterTimeConstant;
        if (auto status = MediaAvSyncPlanValidator::validate(synchronization);
            !status) {
            return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
                status.error());
        }
    }
    if (!audio.resolvedOutput ||
        (audio.branchMode == MediaBranchMode::TranscodeFrame && !audio.selectedResampler)) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::invalidArgument("audio output requires resolved format and selected processing"));
    }
    auto edgePolicies = MediaRealtimeEdgePolicyPlanner::planSynchronizedSource(
        outer.queues, synchronization.startup, *synchronization.members);
    if (!edgePolicies) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            edgePolicies.error());
    }

    if (!outer.resourceLedger) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "A/V protocol output requires the planned graph resource ledger"));
    }
    const MediaAvSyncGroupKey groupKey("realtime.av");
    auto plannedOutput = MediaRealtimeAvOutputRuntimePlanner::plan(
        {groupKey, *audio.resolvedOutput, *outer.resourceLedger,
         audio.branchMode == MediaBranchMode::CopyPacket
             ? std::optional<MediaEdgePolicy>(edgePolicies.value().startupAudioRelease) : std::nullopt,
         facts.value().timing,
         correction ? std::optional<std::int64_t>(correction->maximumOutputBlockSamples) : std::nullopt,
         outer.outputLayout, outer.outputTransport, outputFrameRate, outer.deployment ? &*outer.deployment : nullptr, preparedEmission},
        std::move(outputSynchronization), output);
    if (!plannedOutput) {
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(plannedOutput.error());
    }
    auto outputPlan = std::move(plannedOutput).value();
    if (synchronization.startup.outputLeadNs != outputPlan.synchronization.startup.outputLeadNs)
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::invalidArgument("Shared A/V source and output disagree on protocol timing"));
    // Reacquisition publishes the coordinator epoch directly. Bind the same full
    // activation lead used when the initial prepared video is reanchored.
    synchronization.startup.outputLeadNs = outputPlan.activationOutputLead;
    if (!mediaVideoStartupUsesFrameRate(synchronization.startup.videoReadiness))
        return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(
            ::media::ErrorInfo::invalidArgument("Shared A/V requires post-release video timing"));
    auto transition = MediaAvGenerationTransitionPlanner::plan(
        outputPlan.protocolOutput,
        *synchronization.sourceClockMode,
        audio.branchMode,
        outer.videoPlan, *synchronization.startup.videoReadiness, outer.presentationCount,
        *facts.value().timing.acknowledgementTimeout);
    auto reservationStorage = MediaOutputReservationStoragePlanner::plan(MediaRuntimeLineageAllocation{});
    if (!reservationStorage) return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::failure(reservationStorage.error());
    return ::media::Result<MediaRealtimeAvSyncRuntimePlan>::success(
        MediaRealtimeAvSyncRuntimePlan{
          MediaRealtimeAvSourceRuntimePlan{MediaRealtimeAvSourcePlanningProducts{
            std::move(audio),
            std::move(outer.isolatedAudioInput),
            groupKey,
            std::move(synchronization),
            std::move(facts.value().assembly),
            outer.queues,
            std::move(edgePolicies).value(),
            outer.threadingPolicy,
            outputPlan.activationOutputLead,
            outer.videoPlan.filterActive,
            std::move(transition),
            static_cast<const MediaRealtimeAvSourceTimingFacts&>(facts.value().timing),
            correction
                ? std::optional<MediaAudioCorrectionReachabilityPlan>(
                      correction->correction)
                : std::nullopt, audioServoPolicy, MediaRtpControlDelivery::RawProtocolOwner}, std::move(reservationStorage).value()}, *outer.avSyncComponentBounds, facts.value().timing, std::move(outputPlan.edgePolicies), std::move(outputPlan.canonicalAudioInputPolicy), outputPlan.outputAdapter, outputPlan.scheduling, std::move(outputPlan.protocolOutput),
            std::move(outputPlan.datagramTransport), std::move(outputPlan.encoderFifoRetention)});
}

} // namespace media::ffmpeg::graph
