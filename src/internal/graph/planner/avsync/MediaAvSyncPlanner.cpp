#include "internal/graph/planner/avsync/MediaAvSyncPlanner.h"
#include "internal/graph/planner/avsync/MediaRtpInputIdentitySuffix.h"

#include "internal/graph/planner/MediaRtpClockLivenessPolicy.h"
#include "internal/graph/planner/avsync/MediaAvSyncPlanValidator.h"
#include "internal/graph/planner/avsync/MediaAvSynchronizationPolicyPlanner.h"
#include "internal/graph/planner/avsync/MediaAvSyncStartupPolicyPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeRequestClassifier.h"
#include "internal/graph/planner/realtime/MediaAvSourceCapacityFacts.h"

#include <cstdint>
#include <string>

namespace media::ffmpeg::graph {
namespace {

constexpr std::int64_t Millisecond = 1'000'000;
constexpr std::int64_t Second = 1'000'000'000;

constexpr MediaRunningTime runningTime(std::int64_t nanoseconds) noexcept
{
    return MediaRunningTime::fromNanoseconds(nanoseconds);
}

void planSourceAudioServo(MediaAvSyncFixedFields& plan)
{
    plan.audioServo.deadbandNs = runningTime(Millisecond);
    plan.audioServo.phaseFilterTimeConstantNs = runningTime(250 * Millisecond);
    plan.audioServo.proportionalGainPpmPerSecond = 20'000;
    plan.audioServo.integralGainPpmPerSecondSquared = 1'000;
    plan.audioServo.integratorLimitPpm = 2'000;
    plan.audioServo.frequencyFeedForwardNumerator = 1;
    plan.audioServo.frequencyFeedForwardDenominator = 1;
    plan.audioServo.frequencyDeadbandPpm = 10;
    plan.audioServo.maximumMeasuredFrequencyPpm = 10'000;
    plan.audioServo.recoveryExitFrequencyPpm = 500;
    plan.audioServo.antiWindupMode =
        MediaAudioServoAntiWindupMode::ConditionalIntegration;
    plan.audioServo.minimumUpdateIntervalNs = runningTime(10 * Millisecond);
    plan.audioServo.maximumMeasurementGapNs = runningTime(Second);
    plan.audioServo.maximumSlewPpmPerSecond = 100;
    plan.audioServo.normalCorrectionLimitPpm = 1000;
    plan.audioServo.recoveryCorrectionLimitPpm = 5000;
    plan.audioServo.recoveryEnterThresholdNs = runningTime(100 * Millisecond);
    plan.audioServo.recoveryExitThresholdNs = runningTime(50 * Millisecond);
    plan.audioServo.recoveryExitHoldNs = runningTime(500 * Millisecond);
    plan.audioServo.correctionLookaheadWindows = 2;

}

::media::Result<MediaAvSyncRtpInputPlan> planRtpInput(
    const MediaRealtimeRtpTranscodeRequest& request,
    MediaAvSourceLifecycleMode lifecycleMode)
{
    const bool hasAudio = request.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo;
    const bool videoSource = request.parameters.execution.streamSet == MediaTranscodeStreamSet::VideoOnly &&
        lifecycleMode == MediaAvSourceLifecycleMode::PreserveActivatedOutput;
    const auto& audio = request.input.audioRtp;
    if ((!hasAudio && !videoSource) ||
        !request.input.videoRtp.payloadType || !request.input.videoRtp.clockRate ||
        (hasAudio && (!audio.payloadType || !audio.clockRate)) ||
        (!hasAudio && (!audio.url.empty() || !audio.codecName.empty() ||
                      audio.payloadType || audio.clockRate || audio.channels || audio.fmtp))) {
        return ::media::Result<MediaAvSyncRtpInputPlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Synchronized RTP requires payload types and clock rates matching the planned source members"));
    }

    MediaAvSyncRtpInputPlan input;
    const std::string& groupIdentity = request.mediaId;

    input.videoInput.identity = groupIdentity + MediaRtpVideoInputIdentitySuffix;
    input.videoInput.payloadType = *request.input.videoRtp.payloadType;
    input.videoInput.clockRate = *request.input.videoRtp.clockRate;
    if (hasAudio) {
        input.audioInput.identity = groupIdentity + MediaRtpAudioInputIdentitySuffix;
        input.audioInput.payloadType = *audio.payloadType;
        input.audioInput.clockRate = *audio.clockRate;
    }
    input.input.streamAssociationMode = hasAudio
        ? MediaAvSyncRtpStreamAssociationMode::PlannedStreamPair
        : MediaAvSyncRtpStreamAssociationMode::PlannedSingleStream;
    input.input.rtcpCompositionMode =
        MediaRtcpCompositionMode::ReducedSizeRfc5506;
    input.input.identityEvidenceTimeoutNs = runningTime(
        static_cast<std::int64_t>(MediaRtpClockLivenessPolicy::CnameTimeoutMs) *
        Millisecond);
    input.input.commonEpochPolicy =
        MediaRtpCommonEpochPolicy::EarliestLockedSenderReportSourceTime;
    input.input.requireSenderReports = true;
    input.input.senderReportTimeoutNs = runningTime(
        static_cast<std::int64_t>(
            MediaRtpClockLivenessPolicy::SenderReportTimeoutMs) *
        Millisecond);
    input.input.maximumExtrapolationNs = runningTime(
        static_cast<std::int64_t>(
            MediaRtpClockLivenessPolicy::MaximumExtrapolationMs) *
        Millisecond);
    switch (lifecycleMode) {
    case MediaAvSourceLifecycleMode::FailSessionOnSourceLoss:
        input.input.clockLossPolicy = MediaRtpClockLossPolicy::FailOnDegraded;
        input.input.secondaryClockLossPolicy = MediaRtpClockLossPolicy::FailOnExpired;
        break;
    case MediaAvSourceLifecycleMode::PreserveActivatedOutput:
        input.input.clockLossPolicy = MediaRtpClockLossPolicy::InvalidateAndWait;
        input.input.secondaryClockLossPolicy = MediaRtpClockLossPolicy::InvalidateAndWait;
        break;
    default:
        return ::media::Result<MediaAvSyncRtpInputPlan>::failure(
            ::media::ErrorInfo::invalidArgument("Unknown source lifecycle mode"));
    }
    input.input.maximumInterStreamClockOffsetSkewNs =
        runningTime(50 * Millisecond);
    input.input.maximumSenderClockRateErrorPpm = 1'000;
    input.input.maximumSenderClockResidualNs = runningTime(250 * Millisecond);
    return ::media::Result<MediaAvSyncRtpInputPlan>::success(std::move(input));
}

void planTsInput(MediaAvSyncFixedPlan& plan,
                 const MediaRealtimeRtpTranscodeRequest& request,
                 const MediaTsAudioVideoSelectedProgramPlan& selected)
{
    const auto& program = selected.selection;
    plan.sourceClockMode = MediaAvSyncSourceClockMode::MpegTsPcr;
    plan.controlGenerationPolicy =
        MediaControlGenerationPolicy::OptionalExactWhenPresent;
    plan.mpegTsInput.emplace();
    plan.mpegTsInput->programNumber = program.programNumber;
    plan.mpegTsInput->programMapPid = program.programMapPid;
    plan.mpegTsInput->videoPid = program.video.elementaryPid;
    plan.mpegTsInput->audioPid = program.audio.elementaryPid;
    const std::string& groupIdentity = request.mediaId;
    plan.startup.videoIdentity = groupIdentity + ".pid." +
                                 std::to_string(program.video.elementaryPid);
    plan.startup.audioIdentity = groupIdentity + ".pid." +
                                 std::to_string(program.audio.elementaryPid);
    plan.mpegTsInput->pcrPid = program.pcrPid;
}

::media::Status validateFixedRequest(
    const MediaRealtimeRtpTranscodeRequest& request, const MediaAvSynchronizationDomain& domain,
    MediaBranchMode audioBranchMode, std::optional<int> resolvedOutputAudioSampleRate,
    const MediaAvSyncCapacityFacts* capacity, bool preparedDemux)
{
    if (request.mediaId.empty()) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V synchronization requires an explicit media identity"));
    }
    const bool sourceContribution =
        std::holds_alternative<MediaAvSourceContributionDomain>(domain);
    if (capacity && !std::holds_alternative<std::reference_wrapper<const MediaRealtimeGraphResourceLedgerPlan>>(*capacity) &&
        (!sourceContribution || preparedDemux))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Prepared storage capacity belongs only to an RTP source contribution"));
    const bool hasAudio = request.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo;
    const bool videoSource = sourceContribution &&
        request.parameters.execution.streamSet == MediaTranscodeStreamSet::VideoOnly &&
        MediaRealtimeRequestClassifier::rawRtpInput(request);
    if (!hasAudio && !videoSource) {
        return ::media::Status::failure(
            ::media::ErrorInfo::unsupported("Synchronization requires A/V or a video-only RTP contribution"));
    }
    if (hasAudio != resolvedOutputAudioSampleRate.has_value() ||
        (resolvedOutputAudioSampleRate && *resolvedOutputAudioSampleRate <= 0)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::notInitialized(
                "A/V synchronization requires a resolved output audio sample rate"));
    }
    if ((hasAudio && audioBranchMode != MediaBranchMode::CopyPacket &&
                    audioBranchMode != MediaBranchMode::TranscodeFrame) ||
        (!hasAudio && audioBranchMode != MediaBranchMode::Drop)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V synchronization requires a planned audio execution branch"));
    }
    if (sourceContribution && hasAudio && audioBranchMode != MediaBranchMode::TranscodeFrame) {
        return ::media::Status::failure(
            ::media::ErrorInfo::unsupported("Source contribution requires frame audio processing"));
    }
    if (!sourceContribution) {
        if (auto status = MediaAvSyncPlanValidator::validateDomain(
                std::get<MediaAvSyncPlan>(domain), MediaAvSyncDomainRole::ContinuousOutput); !status)
            return status;
    }
    return ::media::Status::success();
}

} // namespace

::media::Result<MediaAvSyncRtpInputPlan> MediaAvSyncPlanner::planRtpInputClock(
    const MediaRealtimeRtpTranscodeRequest& request,
    MediaAvSourceLifecycleMode lifecycleMode)
{
    if (request.mediaId.empty()) {
        return ::media::Result<MediaAvSyncRtpInputPlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V RTP input clock requires an explicit media identity"));
    }
    return planRtpInput(request, lifecycleMode);
}

::media::Result<MediaAvSyncFixedPlan> MediaAvSyncPlanner::prepareFixed(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaTsAudioVideoSelectedProgramPlan* selectedTsProgram,
    MediaAvSynchronizationDomain domain,
    const MediaAvSyncPreparedDemuxTimestampFacts* preparedDemuxFacts,
    std::optional<MediaAvSyncCaptureClockPlan> captureClock,
    MediaAvSyncStartupFixedPolicy startup,
    MediaBranchMode audioBranchMode,
    std::optional<int> resolvedOutputAudioSampleRate)
{
    if (auto status = validateFixedRequest(request, domain, audioBranchMode, resolvedOutputAudioSampleRate,
            nullptr, preparedDemuxFacts != nullptr); !status)
        return ::media::Result<MediaAvSyncFixedPlan>::failure(status.error());
    const bool sourceContribution = std::holds_alternative<MediaAvSourceContributionDomain>(domain);
    const bool hasAudio = request.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo;
    const auto lifecycleMode = sourceContribution
        ? MediaAvSourceLifecycleMode::PreserveActivatedOutput
        : MediaAvSourceLifecycleMode::FailSessionOnSourceLoss;
    MediaAvSyncFixedPlan plan;
    plan.members = request.parameters.execution.streamSet;
    if (sourceContribution) {
        plan.domainRole = MediaAvSyncDomainRole::SourceContribution;
    } else {
        auto& outputSynchronization = std::get<MediaAvSyncPlan>(domain);
        static_cast<MediaAvSyncFixedFields&>(plan) =
            std::move(static_cast<MediaAvSyncFixedFields&>(outputSynchronization));
        plan.domainRole = MediaAvSyncDomainRole::SharedSourceOutput;
    }
    MediaAvSynchronizationPolicyPlanner::apply(plan);
    plan.sourceLifecycle = MediaAvSourceLifecyclePlan{lifecycleMode};
    plan.startup = std::move(startup);
    plan.startup.trimAudioToCommonStart =
        audioBranchMode == MediaBranchMode::TranscodeFrame;
    plan.recovery.suspectThresholdNs = runningTime(100 * Millisecond);
    plan.recovery.reacquisitionTimeoutNs = runningTime(10 * Second);
    if (hasAudio) {
        planSourceAudioServo(plan);
        plan.audioServo.outputSampleRate = resolvedOutputAudioSampleRate;
    }

    if (captureClock.has_value() != (request.input.type == RealtimeInputType::Hdmi))
        return ::media::Result<MediaAvSyncFixedPlan>::failure(
            ::media::ErrorInfo::invalidArgument("capture clock facts must match the input type"));
    if (captureClock) {
        if (selectedTsProgram || preparedDemuxFacts || sourceContribution)
            return ::media::Result<MediaAvSyncFixedPlan>::failure(
                ::media::ErrorInfo::invalidArgument("capture requires a shared source/output clock domain"));
        plan.sourceClockMode = MediaAvSyncSourceClockMode::CaptureMonotonic;
        plan.controlGenerationPolicy = MediaControlGenerationPolicy::RequiredExact;
        plan.captureClock = captureClock;
        plan.startup.videoIdentity = request.mediaId + ".capture.video";
        plan.startup.audioIdentity = request.mediaId + ".capture.audio";
    } else if (MediaRealtimeRequestClassifier::rawRtpInput(request)) {
        auto rtpInput = planRtpInput(request, lifecycleMode);
        if (!rtpInput) {
            return ::media::Result<MediaAvSyncFixedPlan>::failure(rtpInput.error());
        }
        plan.sourceClockMode = MediaAvSyncSourceClockMode::RtpSenderReports;
        plan.controlGenerationPolicy =
            MediaControlGenerationPolicy::OptionalExactWhenPresent;
        plan.rtpInput = std::move(rtpInput).value();
        plan.startup.videoIdentity = plan.rtpInput->videoInput.identity;
        plan.startup.audioIdentity = plan.rtpInput->audioInput.identity;
        if (selectedTsProgram || preparedDemuxFacts) {
            return ::media::Result<MediaAvSyncFixedPlan>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "RTP input clock rejects MPEG-TS and demux input facts"));
        }
    } else if (MediaRealtimeRequestClassifier::mpegTsUdpInput(request)) {
        if (!selectedTsProgram) {
            return ::media::Result<MediaAvSyncFixedPlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "MPEG-TS A/V synchronization requires planner-selected program identity"));
        }
        if (preparedDemuxFacts) {
            return ::media::Result<MediaAvSyncFixedPlan>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "MPEG-TS input clock rejects demux timestamp facts"));
        }
        planTsInput(plan, request, *selectedTsProgram);
    } else if (MediaRealtimeRequestClassifier::realtimeUrlInput(request)) {
        if (selectedTsProgram || !preparedDemuxFacts ||
            preparedDemuxFacts->videoStreamIndex < 0 ||
            preparedDemuxFacts->audioStreamIndex < 0 ||
            preparedDemuxFacts->videoStreamIndex ==
                preparedDemuxFacts->audioStreamIndex ||
            !preparedDemuxFacts->videoTimeBase.isKnown() ||
            preparedDemuxFacts->videoTimeBase.num <= 0 ||
            preparedDemuxFacts->videoTimeBase.den <= 0 ||
            !preparedDemuxFacts->audioTimeBase.isKnown() ||
            preparedDemuxFacts->audioTimeBase.num <= 0 ||
            preparedDemuxFacts->audioTimeBase.den <= 0) {
            return ::media::Result<MediaAvSyncFixedPlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "URL A/V input clock requires prepared stream time bases"));
        }
        plan.sourceClockMode = MediaAvSyncSourceClockMode::DemuxTimestamps;
        plan.controlGenerationPolicy =
            MediaControlGenerationPolicy::RequiredExact;
        const std::string& groupIdentity = request.mediaId;
        plan.startup.videoIdentity = groupIdentity + ".stream." +
            std::to_string(preparedDemuxFacts->videoStreamIndex);
        plan.startup.audioIdentity = groupIdentity + ".stream." +
            std::to_string(preparedDemuxFacts->audioStreamIndex);
        plan.demuxTimestampInput.emplace(
            MediaAvSyncDemuxTimestampInputPlan{
                preparedDemuxFacts->videoTimeBase,
                preparedDemuxFacts->audioTimeBase,
                plan.startup.maximumInitialSkewNs,
                plan.recovery.hardDiscontinuityThresholdNs,
                1,
                MediaRunningTime::fromNanoseconds(0),
                preparedDemuxFacts->preparedInput,
                preparedDemuxFacts->preparedEvidence});
    } else {
        return ::media::Result<MediaAvSyncFixedPlan>::failure(
            ::media::ErrorInfo::unsupported(
                "Realtime A/V input clock is not supported"));
    }

    return ::media::Result<MediaAvSyncFixedPlan>::success(std::move(plan));
}

::media::Result<MediaAvSyncPlan> MediaAvSyncPlanner::plan(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaTsAudioVideoSelectedProgramPlan* selectedTsProgram,
    MediaAvSynchronizationDomain domain,
    const MediaAvSyncPreparedDemuxTimestampFacts* preparedDemuxFacts,
    std::optional<MediaAvSyncCaptureClockPlan> captureClock,
    MediaAvSyncCapacityFacts capacity,
    const MediaRealtimeDeploymentEnvelope& deployment,
    MediaBranchMode audioBranchMode,
    std::optional<int> resolvedOutputAudioSampleRate)
{
    using Result = ::media::Result<MediaAvSyncPlan>;
    if (auto status = validateFixedRequest(request, domain, audioBranchMode, resolvedOutputAudioSampleRate,
            &capacity, preparedDemuxFacts != nullptr); !status)
        return Result::failure(status.error());
    const auto* ledger = std::get_if<std::reference_wrapper<const MediaRealtimeGraphResourceLedgerPlan>>(&capacity);
    auto outputLead = deployment.encode().transportTiming.senderTransportLead;
    if (const auto* shared = std::get_if<MediaAvSyncPlan>(&domain)) {
        if (!shared->startup.outputLeadNs)
            return Result::failure(::media::ErrorInfo::notInitialized(
                "Shared source/output synchronization requires the planned output lead"));
        outputLead = *shared->startup.outputLeadNs;
    }
    auto startup = preparedDemuxFacts
        ? MediaAvSyncStartupPolicyPlanner::finalizePrepared(preparedDemuxFacts->startup, ledger->get(), outputLead)
        : std::visit([&](const auto& facts) {
            return MediaAvSyncStartupPolicyPlanner::plan(request, facts.get(), outputLead);
        }, capacity);
    if (!startup) return Result::failure(startup.error());
    const auto quantities = static_cast<const MediaAvSyncStartupCapacity&>(startup.value());
    auto fixed = prepareFixed(request, selectedTsProgram, std::move(domain), preparedDemuxFacts, captureClock,
        std::move(static_cast<MediaAvSyncStartupFixedPolicy&>(startup.value())),
        audioBranchMode, resolvedOutputAudioSampleRate);
    if (!fixed) return Result::failure(fixed.error());
    return bind(std::move(fixed).value(), quantities);
}

::media::Result<MediaAvSyncPlan> MediaAvSyncPlanner::bind(
    MediaAvSyncFixedPlan fixed, const MediaAvSyncStartupCapacity& capacity)
{
    if (auto status = MediaAvSyncPlanValidator::validatePolicy(MediaAvSyncPlanView(fixed, capacity)); !status)
        return ::media::Result<MediaAvSyncPlan>::failure(status.error());
    MediaAvSyncPlan plan;
    static_cast<MediaAvSyncFixedFields&>(plan) = std::move(static_cast<MediaAvSyncFixedFields&>(fixed));
    static_cast<MediaAvSyncStartupFixedPolicy&>(plan.startup) = std::move(fixed.startup);
    static_cast<MediaAvSyncStartupCapacity&>(plan.startup) = capacity;
    return ::media::Result<MediaAvSyncPlan>::success(std::move(plan));
}

} // namespace media::ffmpeg::graph
