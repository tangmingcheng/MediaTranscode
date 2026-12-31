#include "internal/graph/planner/realtime/MediaRealtimeAvSyncRuntimePlanValidator.h"

#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"
#include "internal/graph/planner/video/MediaVideoDisplayGridPlanner.h"
#include "internal/graph/planner/avsync/MediaAvGenerationTransitionPlanner.h"
#include "internal/graph/planner/avsync/MediaAvSyncPlanValidator.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpTranscodePlanner.h"
#include "internal/graph/planner/realtime/MediaAudioCorrectionReachabilityPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncComponentBoundsPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncRuntimeInputValidator.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSourceClockPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncRuntimeOutputValidator.h"
#include "internal/graph/planner/realtime/MediaRealtimeEdgePolicyPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncPlanningFactsResolver.h"

#include <cstdint>
#include <limits>
#include <string>

namespace media::ffmpeg::graph {

::media::Status MediaRealtimeAvSyncRuntimePlanValidator::validate(
    const MediaRealtimeRtpTranscodePlan& outer,
    const MediaRealtimeAvSyncRuntimePlan& runtime)
{
    const auto invalid = [](const char* field) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                std::string("Invalid synchronized runtime product: ") + field));
    };
    const bool audioCopy =
        runtime.audioPipeline.branchMode == MediaBranchMode::CopyPacket;
    const bool audioTranscode =
        runtime.audioPipeline.branchMode == MediaBranchMode::TranscodeFrame;
    if (!audioCopy && !audioTranscode) {
        return ::media::Status::failure(
            ::media::ErrorInfo::unsupported(
                "Synchronized runtime product requires copy or frame transcode audio"));
    }
    if (outer.videoPlan.branchMode != MediaBranchMode::TranscodeFrame) {
        return ::media::Status::failure(
            ::media::ErrorInfo::unsupported(
                "Synchronized runtime product rejects video packet copy"));
    }
    const bool coded = runtime.synchronization.startup.videoReadiness ==
        MediaVideoStartupReadiness::AccessUnitPresentationSpan;
    if (coded != outer.videoPlan.displayGrid.has_value())
        return invalid("RTP AU readiness and display grid");
    if (outer.videoPlan.sharedSource && outer.videoPlan.sharedSource->copy &&
        outer.videoPlan.sharedSource->copy->frameProduct !=
            (coded ? MediaVideoFrameLineageProduct::SourceDisplayPoint : MediaVideoFrameLineageProduct::CanonicalInterval))
        return invalid("Source copy must preserve the planned decoder frame product");
    if (coded) {
        const auto& rate = outer.videoParameters.frameRate;
        if (outer.videoPlan.selected.decoderLineagePropagation != MediaVideoLineagePropagation::CodecCopyOpaque ||
            !outer.videoPlan.selected.decoder.preparedOpaqueRetention || !outer.videoPlan.maximumFrameDuplicationGap ||
            !runtime.planningFacts.inputVideoClockRate || !rate.numerator || !rate.denominator)
            return invalid("RTP AU decoder and display grid facts");
        const auto grid = planMediaVideoDisplayGrid(runtime.groupKey.value(),
            *runtime.planningFacts.inputVideoClockRate, *outer.videoPlan.maximumFrameDuplicationGap,
            {*rate.numerator, *rate.denominator});
        if (!grid || *outer.videoPlan.displayGrid != grid.value()) return invalid("RTP display grid bound");
    }
    const auto synchronizationStatus = audioTranscode
        ? MediaAvSyncPlanValidator::validate(runtime.synchronization)
        : MediaAvSyncPlanValidator::validatePolicy(runtime.synchronization);
    if (runtime.groupKey.value() != "realtime.av" ||
        !synchronizationStatus ||
        !runtime.synchronization.startup.trimAudioToCommonStart ||
        *runtime.synchronization.startup.trimAudioToCommonStart !=
            audioTranscode) {
        return invalid("group or synchronization plan");
    }
    auto selectedBounds = MediaRealtimeAvSyncComponentBoundsPlanner::plan(
        runtime.queues, runtime.audioPipeline);
    if (!selectedBounds ||
        selectedBounds.value() != runtime.componentBounds) {
        return invalid("selected component bounds");
    }
    MediaRealtimeOutputPlanningDraft selectedOutput;
    if (runtime.planningFacts.outputVideoRtpPacketization &&
        runtime.planningFacts.outputAudioRtpPacketization) {
        selectedOutput.videoOutput.scheduledPacketization =
            runtime.planningFacts.outputVideoRtpPacketization;
        selectedOutput.audioOutput.scheduledPacketization =
            runtime.planningFacts.outputAudioRtpPacketization;
    }
    auto selectedFacts = MediaRealtimeAvSyncPlanningFactsResolver::resolve(
        outer, runtime.audioPipeline, runtime.componentBounds,
        runtime.isolatedAudioInput ? &*runtime.isolatedAudioInput : nullptr,
        selectedOutput,
        runtime.synchronization);
    if (!selectedFacts || (selectedFacts.value().timing != runtime.planningFacts ||
                           selectedFacts.value().assembly != runtime.assembly)) {
        return invalid("selected planning facts");
    }
    const auto& assembly = runtime.assembly;
    const auto* canonicalVideo = std::get_if<MediaCanonicalVideoAssemblyTiming>(
        &assembly.video.timing);
    const bool timingMatchesSource = runtime.synchronization.sourceClockMode == MediaAvSyncSourceClockMode::CaptureMonotonic
        ? std::holds_alternative<MediaCaptureVideoAssemblyTiming>(assembly.video.timing)
        : runtime.synchronization.startup.videoReadiness == MediaVideoStartupReadiness::AccessUnitPresentationSpan
            ? runtime.synchronization.sourceClockMode == MediaAvSyncSourceClockMode::RtpSenderReports &&
              std::holds_alternative<MediaRtpAccessUnitAssemblyTiming>(assembly.video.timing)
            : canonicalVideo && canonicalVideo->decodeOrder == MediaDecodeOrderMode::ReorderedRequiresDecodeTime;
    if (!timingMatchesSource || !assembly.audio || assembly.generationPolicy !=
            MediaInitialGenerationPolicy::FirstLockedOnlyFailOnChange ||
        assembly.initialGeneration != MediaFirstLockedSourceGeneration ||
        assembly.evidencePolicy !=
            MediaClockEvidencePolicy::RequireLockedFailOnDegradedOrReacquire ||
        assembly.video.sourceIdentity.empty() ||
        assembly.audio->sourceIdentity.empty() ||
        !runtime.synchronization.startup.videoIdentity ||
        !runtime.synchronization.startup.audioIdentity ||
        assembly.video.sourceIdentity !=
            *runtime.synchronization.startup.videoIdentity ||
        assembly.audio->sourceIdentity !=
            *runtime.synchronization.startup.audioIdentity ||
        runtime.planningFacts.inputVideoIdentity !=
            runtime.synchronization.startup.videoIdentity ||
        runtime.planningFacts.inputAudioIdentity !=
            runtime.synchronization.startup.audioIdentity ||
        assembly.audio->decodeOrder !=
            MediaDecodeOrderMode::PresentationOrderNoReorder ||
        !runtime.synchronization.startup.videoCapacity ||
        !runtime.synchronization.startup.audioCapacity ||
        assembly.video.acquiringCapacity == 0 ||
        assembly.audio->acquiringCapacity == 0 ||
        assembly.video.acquiringCapacity !=
            *runtime.synchronization.startup.videoCapacity ||
        assembly.audio->acquiringCapacity !=
            *runtime.synchronization.startup.audioCapacity ||
        !runtime.synchronization.startup.maximumWaitNs ||
        assembly.video.acquiringTimeout <=
            MediaRunningTime::fromNanoseconds(0) ||
        assembly.audio->acquiringTimeout <=
            MediaRunningTime::fromNanoseconds(0) ||
        assembly.video.acquiringTimeout !=
            *runtime.synchronization.startup.maximumWaitNs ||
        assembly.audio->acquiringTimeout !=
            *runtime.synchronization.startup.maximumWaitNs) {
        return invalid("production assembly common contract");
    }
    if (audioTranscode) {
        auto expectedCorrection = MediaAudioCorrectionReachabilityPlanner::plan(
            runtime.audioServoPolicy, runtime.planningFacts);
        if (!expectedCorrection || !runtime.audioCorrection ||
            *runtime.audioCorrection != expectedCorrection.value().correction ||
            !runtime.synchronization.audioServo.commandLeadNs ||
            !runtime.synchronization.audioServo.compensationWindowNs ||
            !runtime.synchronization.audioServo.frequencyFilterTimeConstantNs ||
            *runtime.synchronization.audioServo.commandLeadNs !=
                expectedCorrection.value().commandLead ||
            *runtime.synchronization.audioServo.compensationWindowNs !=
                expectedCorrection.value().compensationWindow ||
            *runtime.synchronization.audioServo.frequencyFilterTimeConstantNs !=
                expectedCorrection.value().frequencyFilterTimeConstant) {
            return invalid("audio correction derivation");
        }
        if (!runtime.encoderFifoRetention || !runtime.audioPipeline.resolvedOutput ||
            !runtime.audioPipeline.selectedResampler) {
            return invalid("audio encoder FIFO retention facts");
        }
        auto expectedRetention = MediaAudioEncoderFifoRetentionPlan::create(
            *runtime.audioPipeline.resolvedOutput,
            expectedCorrection.value().maximumOutputBlockSamples);
        if (!expectedRetention || *runtime.encoderFifoRetention != expectedRetention.value()) {
            return invalid("audio encoder FIFO retention derivation");
        }
    } else if (runtime.encoderFifoRetention || runtime.audioCorrection ||
               runtime.synchronization.audioServo.commandLeadNs ||
               runtime.synchronization.audioServo.compensationWindowNs ||
               runtime.synchronization.audioServo.frequencyFilterTimeConstantNs) {
        return invalid("packet copy contains audio correction facts");
    }
    const auto videoBytes =
        runtime.synchronization.startup.videoByteCapacity;
    const auto audioBytes =
        runtime.synchronization.startup.audioByteCapacity;
    if (!videoBytes || !audioBytes || *videoBytes == 0 || *audioBytes == 0 ||
        *videoBytes > (std::numeric_limits<std::uint64_t>::max)() -
                          *audioBytes) {
        return invalid("edge-policy byte facts");
    }
    auto expectedEdges = MediaRealtimeEdgePolicyPlanner::
        planWithAvStartupRelease(
            runtime.queues, *videoBytes + *audioBytes,
            runtime.queues.packet,
            *runtime.synchronization.startup.videoCapacity,
            *runtime.synchronization.startup.audioCapacity);
    if (!expectedEdges || runtime.edgePolicies != expectedEdges.value()) {
        return invalid("edge-policy product");
    }
    if (auto status = validateThreading(runtime.threadingPolicy); !status) return status;
    if (runtime.transition.acknowledgementTimeout <=
            MediaRunningTime::fromNanoseconds(0) ||
        !runtime.planningFacts.acknowledgementTimeout ||
        runtime.transition.acknowledgementTimeout !=
            *runtime.planningFacts.acknowledgementTimeout) {
        return invalid("transition timeout");
    }
    if (runtime.outputAdapter == MediaAvSyncOutputAdapterKind::RtspPublication) {
        if (runtime.datagramTransport || !std::holds_alternative<MediaScheduledRtspPublicationPlan>(runtime.protocolOutput))
            return invalid("RTSP publication transport");
    } else {
        if (!runtime.datagramTransport) return invalid("missing datagram transport");
        if (runtime.outputAdapter !=
                MediaAvSyncOutputAdapterKind::ScheduledSeparateRtp &&
            runtime.outputAdapter != MediaAvSyncOutputAdapterKind::ProjectMpegTs) {
            return invalid("output adapter");
        }
        auto activatedTransport = runtime.datagramTransport->activate(
            runtime.assembly.initialGeneration);
        if (!activatedTransport) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Invalid AudioVideo runtime product: Datagram transport activation: " +
                activatedTransport.error().message));
        }
        if (runtime.datagramTransport->sessionKey() != runtime.groupKey.value() ||
            runtime.datagramTransport->serviceScopeId().empty() ||
            runtime.datagramTransport->remoteEndpoints().empty() ||
            activatedTransport.value().shaping.sessionKey() !=
                runtime.groupKey.value() ||
            activatedTransport.value().shaping.generation() !=
                runtime.assembly.initialGeneration) {
            return invalid("Datagram transport product");
        }
        if (const auto* ts = std::get_if<MediaProjectMpegTsRuntimeOutputPlan>(&runtime.protocolOutput)) {
            auto service = MediaTsPrefixServicePlan::create(*ts, activatedTransport.value().shaping,
                runtime.datagramTransport->remoteEndpoints());
            if (!service) return ::media::Status::failure(service.error());
        }
    }
    if (runtime.videoFilterActive != outer.videoPlan.filterActive)
        return invalid("video filter execution");
    if (!mediaVideoStartupUsesFrameRate(runtime.synchronization.startup.videoReadiness))
        return invalid("shared A/V video readiness");
    const auto expected = MediaAvGenerationTransitionPlanner::plan(
        runtime.protocolOutput,
        *runtime.synchronization.sourceClockMode,
        runtime.audioPipeline.branchMode,
        outer.videoPlan, *runtime.synchronization.startup.videoReadiness, outer.presentationCount,
        runtime.transition.acknowledgementTimeout);
    if (runtime.transition.participants.size() !=
        expected.participants.size()) {
        return invalid("transition participant count");
    }
    for (std::size_t index = 0; index < expected.participants.size(); ++index) {
        if (runtime.transition.participants[index].participant !=
                expected.participants[index].participant ||
            runtime.transition.participants[index].requiredChildren !=
                expected.participants[index].requiredChildren) {
            return invalid("transition participant children");
        }
    }
    if (audioTranscode) {
        const auto& correction = *runtime.audioCorrection;
        const bool reachabilitySumRepresentable =
            correction.worstCaseInFlightSamples >= 0 &&
            correction.mailboxDeliveryMarginSamples > 0 &&
            correction.maximumResamplerOutputBlockSamples > 0 &&
            correction.worstCaseInFlightSamples <=
            std::numeric_limits<std::int64_t>::max() -
                correction.mailboxDeliveryMarginSamples &&
            correction.worstCaseInFlightSamples +
                correction.mailboxDeliveryMarginSamples <=
            std::numeric_limits<std::int64_t>::max() -
                correction.maximumResamplerOutputBlockSamples;
        if (correction.outputSampleRate <= 0 ||
            correction.epochOutputSampleIndex != 0 ||
            correction.worstCaseInFlightSamples < 0 ||
            correction.mailboxDeliveryMarginSamples <= 0 ||
            correction.maximumResamplerOutputBlockSamples <= 0 ||
            correction.mailboxCapacity != runtime.queues.frame ||
            !reachabilitySumRepresentable ||
            correction.commandLeadSamples <=
            correction.worstCaseInFlightSamples +
                correction.mailboxDeliveryMarginSamples +
                correction.maximumResamplerOutputBlockSamples ||
            !runtime.synchronization.audioServo.outputSampleRate ||
            correction.outputSampleRate !=
            *runtime.synchronization.audioServo.outputSampleRate) {
            return invalid("audio correction reachability");
        }
    }
    if (auto inputStatus =
            MediaRealtimeAvSyncRuntimeInputValidator::validate(
                {outer.inputType, outer.inputLayout, outer.input, outer.videoPlan.sourceStreamIndex,
                 outer.videoPlan.inputCodecName, runtime.audioPipeline,
                 runtime.isolatedAudioInput ? &*runtime.isolatedAudioInput : nullptr, nullptr},
                runtime.synchronization, runtime.planningFacts, runtime.assembly);
        !inputStatus) {
        return inputStatus;
    }
    if (auto outputStatus =
            MediaRealtimeAvSyncRuntimeOutputValidator::validate(
                outer, runtime);
        !outputStatus) {
        return outputStatus;
    }
    return ::media::Status::success();
}

::media::Status MediaRealtimeAvSyncRuntimePlanValidator::validateThreading(
    const MediaThreadingPolicy& policy)
{
    if (policy.mode != MediaThreadingMode::PerNodeWorker ||
        policy.priority != MediaThreadPriority::High ||
        policy.maxWorkerThreads != 0 ||
        policy.pinWorkers ||
        !policy.collectWorkerMetrics) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Invalid synchronized runtime product: threading product"));
    }
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
