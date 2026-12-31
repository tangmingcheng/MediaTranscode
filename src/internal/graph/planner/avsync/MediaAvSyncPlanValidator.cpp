#include "internal/graph/planner/avsync/MediaAvSyncPlanValidator.h"
#include "internal/graph/sync/MediaAudioDriftServoLimits.h"
#include "internal/graph/sync/MediaAudioDriftServoPolicyValidator.h"

#include <optional>
#include <limits>
#include <string>

namespace media::ffmpeg::graph {
namespace {

::media::Status invalid(const char* field)
{
    return ::media::Status::failure(
        ::media::ErrorInfo::invalidArgument(
            std::string("Incomplete or inconsistent A/V synchronization plan: ") + field));
}

template <typename T>
bool positive(const std::optional<T>& value)
{
    return value && *value > 0;
}

bool positive(const std::optional<MediaRunningTime>& value)
{
    return value && *value > MediaRunningTime::fromNanoseconds(0);
}

bool presentText(const std::optional<std::string>& value)
{
    return value && !value->empty();
}

bool validByteCapacity(const std::optional<std::size_t>& units,
                       const std::optional<std::uint64_t>& maximumUnitBytes,
                       const std::optional<std::uint64_t>& bytes)
{
    constexpr auto MaximumSerialized = static_cast<std::uint64_t>(
        std::numeric_limits<std::int64_t>::max());
    return positive(units) && positive(maximumUnitBytes) && positive(bytes) &&
           *maximumUnitBytes <= MaximumSerialized && *bytes <= MaximumSerialized &&
           *maximumUnitBytes <= *bytes;
}

::media::Status validateMasterClock(const MediaAvSyncPlanView& plan)
{
    if (!plan.controlGenerationPolicy) {
        return invalid("controlGenerationPolicy");
    }
    if (!plan.masterClockMode ||
        *plan.masterClockMode != MediaAvSyncMasterClockMode::SteadyMonotonic) {
        return invalid("masterClockMode");
    }
    if (!positive(plan.canonicalTimeBaseNumerator) ||
        !positive(plan.canonicalTimeBaseDenominator)) {
        return invalid("canonicalTimeBase");
    }

    return ::media::Status::success();
}

::media::Status validateVideoPolicy(const MediaAvSyncPlanView& plan)
{
    const auto& video = plan.video;
    if (!positive(video.earlyHoldThresholdNs) ||
        !positive(video.lateDisplayThresholdNs) ||
        !positive(video.dropThresholdNs) || !video.allowRecoveryRepeat ||
        !positive(video.maximumConsecutiveRecoveryActions) ||
        *video.earlyHoldThresholdNs >= *video.lateDisplayThresholdNs ||
        *video.lateDisplayThresholdNs >= *video.dropThresholdNs) {
        return invalid("ordered video thresholds");
    }

    if (!positive(plan.recovery.hardDiscontinuityThresholdNs) ||
        *video.dropThresholdNs >= *plan.recovery.hardDiscontinuityThresholdNs) {
        return invalid("video hard discontinuity threshold");
    }
    return ::media::Status::success();
}

::media::Status validateMetrics(const MediaAvSyncPlanView& plan)
{
    const auto& metrics = plan.metrics;
    if (!metrics.collectStateAndGeneration || !*metrics.collectStateAndGeneration ||
        !metrics.collectClockEvidence || !*metrics.collectClockEvidence ||
        !metrics.collectQueueDurations || !*metrics.collectQueueDurations ||
        !metrics.collectPhaseErrors || !*metrics.collectPhaseErrors ||
        !metrics.collectAudioCorrection || !*metrics.collectAudioCorrection ||
        !metrics.collectVideoRecoveryCounts || !*metrics.collectVideoRecoveryCounts ||
        !metrics.collectDiscontinuityCounts || !*metrics.collectDiscontinuityCounts ||
        !metrics.collectProtocolClockHealth || !*metrics.collectProtocolClockHealth ||
        !positive(metrics.maximumStartupSkewNs) ||
        !positive(metrics.maximumSteadyP95SkewNs) ||
        !positive(metrics.maximumSteadyP99SkewNs) ||
        !positive(metrics.maximumDriftNsPerHour) ||
        *metrics.maximumSteadyP95SkewNs > *metrics.maximumSteadyP99SkewNs ||
        *metrics.maximumSteadyP99SkewNs > *metrics.maximumStartupSkewNs) {
        return invalid("metrics and acceptance thresholds");
    }
    return ::media::Status::success();
}

::media::Status validateAudioServo(const MediaAvSyncPlanView& plan, bool finalized)
{
    const auto& servo = plan.audioServo;
    if (!positive(servo.deadbandNs) ||
        !positive(servo.phaseFilterTimeConstantNs) ||
        !positive(servo.proportionalGainPpmPerSecond) ||
        !positive(servo.integralGainPpmPerSecondSquared) ||
        !positive(servo.integratorLimitPpm) ||
        !servo.frequencyFeedForwardNumerator ||
        *servo.frequencyFeedForwardNumerator < 0 ||
        !positive(servo.frequencyFeedForwardDenominator) ||
        *servo.frequencyFeedForwardNumerator >
            *servo.frequencyFeedForwardDenominator ||
        !servo.frequencyDeadbandPpm || *servo.frequencyDeadbandPpm < 0 ||
        !positive(servo.maximumMeasuredFrequencyPpm) ||
        !positive(servo.recoveryExitFrequencyPpm) ||
        *servo.frequencyDeadbandPpm >= *servo.recoveryExitFrequencyPpm ||
        *servo.recoveryExitFrequencyPpm >= *servo.maximumMeasuredFrequencyPpm ||
        !servo.antiWindupMode ||
        *servo.antiWindupMode !=
            MediaAudioServoAntiWindupMode::ConditionalIntegration ||
        !positive(servo.minimumUpdateIntervalNs) ||
        !positive(servo.maximumMeasurementGapNs) ||
        !positive(servo.maximumSlewPpmPerSecond) ||
        !positive(servo.normalCorrectionLimitPpm) ||
        !positive(servo.recoveryCorrectionLimitPpm) ||
        !positive(servo.recoveryEnterThresholdNs) ||
        !positive(servo.recoveryExitThresholdNs) ||
        !positive(servo.recoveryExitHoldNs) ||
        !positive(servo.outputSampleRate) ||
        !positive(servo.correctionLookaheadWindows) ||
        *servo.minimumUpdateIntervalNs >= *servo.phaseFilterTimeConstantNs ||
        *servo.phaseFilterTimeConstantNs >= *servo.maximumMeasurementGapNs ||
        *servo.deadbandNs >= *servo.recoveryExitThresholdNs ||
        *servo.recoveryExitThresholdNs >= *servo.recoveryEnterThresholdNs ||
        !positive(plan.recovery.hardDiscontinuityThresholdNs) ||
        *servo.recoveryEnterThresholdNs >=
            *plan.recovery.hardDiscontinuityThresholdNs ||
        *servo.recoveryExitHoldNs < *servo.minimumUpdateIntervalNs ||
        *servo.correctionLookaheadWindows >
            MediaAudioDriftServoLimits::MaximumCorrectionLookaheadWindows ||
        *servo.outputSampleRate > MediaAudioDriftServoLimits::MaximumOutputSampleRate ||
        servo.maximumMeasurementGapNs->nanoseconds() >
            MediaAudioDriftServoLimits::MaximumMeasurementGapNs ||
        servo.recoveryExitHoldNs->nanoseconds() >
            MediaAudioDriftServoLimits::MaximumPolicyDurationNs ||
        *servo.proportionalGainPpmPerSecond >
            MediaAudioDriftServoLimits::MaximumProportionalGainPpmPerSecond ||
        *servo.integralGainPpmPerSecondSquared >
            MediaAudioDriftServoLimits::MaximumIntegralGainPpmPerSecondSquared ||
        *servo.maximumMeasuredFrequencyPpm >
            MediaAudioDriftServoLimits::MaximumMeasuredFrequencyPpm ||
        plan.recovery.hardDiscontinuityThresholdNs->nanoseconds() >
            MediaAudioDriftServoLimits::MaximumHardDiscontinuityNs ||
        *servo.normalCorrectionLimitPpm >
            MediaAudioDriftServoLimits::MaximumNormalCorrectionPpm ||
        *servo.recoveryCorrectionLimitPpm >
            MediaAudioDriftServoLimits::MaximumRecoveryCorrectionPpm ||
        *servo.integratorLimitPpm > *servo.recoveryCorrectionLimitPpm ||
        *servo.maximumSlewPpmPerSecond > *servo.normalCorrectionLimitPpm ||
        *servo.normalCorrectionLimitPpm > *servo.recoveryCorrectionLimitPpm) {
        return invalid("audio servo policy");
    }
    if (!finalized) {
        if (servo.commandLeadNs || servo.compensationWindowNs ||
            servo.frequencyFilterTimeConstantNs) {
            return invalid("incomplete policy contains finalized correction timing");
        }
    } else if (
        !positive(servo.frequencyFilterTimeConstantNs) ||
        !positive(servo.compensationWindowNs) || !positive(servo.commandLeadNs) ||
        !MediaAudioDriftServoPolicyValidator::leadCoversWorstPositiveGap(
            servo.commandLeadNs->nanoseconds(),
            servo.maximumMeasurementGapNs->nanoseconds(),
            *servo.outputSampleRate, *servo.recoveryCorrectionLimitPpm) ||
        *servo.maximumMeasurementGapNs >= *servo.commandLeadNs ||
        *servo.commandLeadNs >= *servo.compensationWindowNs ||
        *servo.compensationWindowNs >= *servo.frequencyFilterTimeConstantNs ||
        servo.compensationWindowNs->nanoseconds() >
            (std::numeric_limits<std::int64_t>::max() -
             MediaAudioDriftServoLimits::NanosecondsPerSecond) /
                *servo.outputSampleRate ||
        servo.compensationWindowNs->nanoseconds() *
                static_cast<std::int64_t>(*servo.outputSampleRate) <
            MediaAudioDriftServoLimits::NanosecondsPerSecond ||
        servo.compensationWindowNs->nanoseconds() *
                static_cast<std::int64_t>(*servo.outputSampleRate) /
                MediaAudioDriftServoLimits::NanosecondsPerSecond >
            std::numeric_limits<int>::max() ||
        servo.frequencyFilterTimeConstantNs->nanoseconds() >
            MediaAudioDriftServoLimits::MaximumPolicyDurationNs ||
        servo.compensationWindowNs->nanoseconds() >
            MediaAudioDriftServoLimits::MaximumPolicyDurationNs) {
        return invalid("finalized audio correction timing");
    }

    return ::media::Status::success();
}

::media::Status validateShared(const MediaAvSyncPlanView& plan, bool finalized)
{
    if (!plan.sourceLifecycle ||
        (plan.sourceLifecycle->mode != MediaAvSourceLifecycleMode::FailSessionOnSourceLoss &&
         plan.sourceLifecycle->mode != MediaAvSourceLifecycleMode::PreserveActivatedOutput))
        return invalid("sourceLifecycle");
    if (!plan.sourceClockMode) return invalid("sourceClockMode");
    if (plan.sourceLifecycle->mode == MediaAvSourceLifecycleMode::PreserveActivatedOutput &&
        *plan.sourceClockMode != MediaAvSyncSourceClockMode::RtpSenderReports)
        return invalid("sourceLifecycle requires authoritative RTP clock evidence");
    if (auto status = validateMasterClock(plan); !status) return status;

    const auto& startup = plan.startup;
    const bool hasAudio = plan.members == MediaTranscodeStreamSet::AudioVideo;
    const bool validAudioStartup = hasAudio
        ? positive(startup.maximumAudioTrimNs) && positive(startup.prerollNs) &&
          *startup.maximumAudioTrimNs <= *startup.prerollNs &&
          validByteCapacity(startup.audioCapacity, startup.maximumAudioUnitBytes,
                            startup.audioByteCapacity) &&
          *startup.audioCapacity <= static_cast<std::size_t>((std::numeric_limits<int>::max)()) &&
          presentText(startup.audioIdentity) && presentText(startup.videoIdentity) &&
          *startup.audioIdentity != *startup.videoIdentity
        : !startup.maximumAudioTrimNs && !startup.audioCapacity &&
          !startup.maximumAudioUnitBytes && !startup.audioByteCapacity &&
          !startup.audioIdentity && startup.trimAudioToCommonStart == false;
    const bool coded = startup.videoReadiness == MediaVideoStartupReadiness::AccessUnitPresentationSpan;
    if (plan.domainRole == MediaAvSyncDomainRole::SharedSourceOutput) {
        const auto required = coded ? MediaVideoGapPolicy::SealGridAtAudioRelease
                                    : MediaVideoGapPolicy::WaitForProgress;
        if (plan.video.gapPolicy != required)
            return invalid("shared output video gap policy and ordered display grid");
    } else if (plan.video.gapPolicy) return invalid("video gap policy outside a shared output");
    if (coded != startup.accessUnitReachNs.has_value() ||
        (coded && (!hasAudio || plan.domainRole != MediaAvSyncDomainRole::SharedSourceOutput ||
                   plan.sourceClockMode != MediaAvSyncSourceClockMode::RtpSenderReports ||
                   !positive(startup.maximumGapNs) || *startup.accessUnitReachNs <= *startup.maximumGapNs)))
        return invalid("RTP startup access unit reach");
    if (!startup.videoReadiness || !encodeMediaVideoStartupReadiness(*startup.videoReadiness) ||
        !startup.requireVideoKeyFrame ||
        startup.requireVideoKeyFrame != mediaVideoStartupKeyFrameRequirement(*startup.videoReadiness) ||
        !startup.trimAudioToCommonStart || !validAudioStartup ||
        !positive(startup.maximumWaitNs) || !positive(startup.prerollNs) ||
        !positive(startup.keyFrameWaitNs) ||
        !positive(startup.maximumInitialSkewNs) || !positive(startup.outputLeadNs) ||
        !positive(startup.maximumGapNs) ||
        !positive(startup.videoCapacity) ||
        !validByteCapacity(startup.videoCapacity, startup.maximumVideoUnitBytes,
                           startup.videoByteCapacity) ||
        *startup.videoCapacity > static_cast<std::size_t>((std::numeric_limits<int>::max)()) ||
        !presentText(startup.videoIdentity) ||
        !startup.allowDegradedClock || *startup.allowDegradedClock) {
        return invalid("ordered startup thresholds");
    }

    const auto ordered = [](const char* relation, MediaRunningTime lhs, MediaRunningTime rhs) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            std::string("Incomplete or inconsistent A/V synchronization plan: ordered startup thresholds: ") +
            relation + " lhs_ns=" + std::to_string(lhs.nanoseconds()) +
            " rhs_ns=" + std::to_string(rhs.nanoseconds())));
    };
    if (*startup.maximumGapNs >= *startup.prerollNs)
        return ordered("maximumGap < preroll", *startup.maximumGapNs, *startup.prerollNs);
    if (*startup.prerollNs >= *startup.keyFrameWaitNs)
        return ordered("preroll < keyFrameWait", *startup.prerollNs, *startup.keyFrameWaitNs);
    if (*startup.keyFrameWaitNs > *startup.maximumWaitNs)
        return ordered("keyFrameWait <= maximumWait", *startup.keyFrameWaitNs, *startup.maximumWaitNs);

    if (hasAudio) {
        if (auto status = validateAudioServo(plan, finalized); !status) return status;
    } else if (plan.audioServo != MediaAvSyncAudioServoPolicy{}) {
        return invalid("video-only source contains audio correction products");
    }

    if (auto status = validateVideoPolicy(plan); !status) return status;
    const auto& video = plan.video;

    const auto& recovery = plan.recovery;
    if (!positive(recovery.suspectThresholdNs) ||
        !positive(recovery.hardDiscontinuityThresholdNs) ||
        !positive(recovery.reacquisitionTimeoutNs) ||
        *video.dropThresholdNs >= *recovery.suspectThresholdNs ||
        *recovery.suspectThresholdNs >= *recovery.hardDiscontinuityThresholdNs ||
        *recovery.hardDiscontinuityThresholdNs >= *recovery.reacquisitionTimeoutNs) {
        return invalid("ordered recovery thresholds");
    }

    if (auto status = validateMetrics(plan); !status) return status;
    return ::media::Status::success();
}

bool validRtpInputStream(const MediaAvSyncRtpInputStreamPlan& stream)
{
    return presentText(stream.identity) && stream.payloadType &&
           *stream.payloadType >= 0 && *stream.payloadType <= 127 &&
           positive(stream.clockRate);
}

bool validRtpOutputStream(const MediaAvSyncRtpOutputStreamPlan& stream)
{
    return presentText(stream.identity) && stream.payloadType &&
           *stream.payloadType >= 0 && *stream.payloadType <= 127 &&
           positive(stream.clockRate) && positive(stream.ssrc) &&
           stream.baseTimestamp && presentText(stream.cname);
}

template<class Plan> ::media::Status validateRtpInput(const Plan& plan)
{
    if (!plan.rtpInput || plan.mpegTsInput || plan.demuxTimestampInput || plan.captureClock ||
        *plan.sourceClockMode != MediaAvSyncSourceClockMode::RtpSenderReports ||
        *plan.controlGenerationPolicy !=
            MediaControlGenerationPolicy::OptionalExactWhenPresent) {
        return invalid("RTP input clock contract");
    }
    const auto& rtp = *plan.rtpInput;
    const bool hasAudio = plan.members == MediaTranscodeStreamSet::AudioVideo;
    const bool validAudio = hasAudio ? validRtpInputStream(rtp.audioInput)
        : !rtp.audioInput.identity && !rtp.audioInput.payloadType && !rtp.audioInput.clockRate;
    const auto association = hasAudio ? MediaAvSyncRtpStreamAssociationMode::PlannedStreamPair
                                     : MediaAvSyncRtpStreamAssociationMode::PlannedSingleStream;
    if (!validRtpInputStream(rtp.videoInput) || !validAudio ||
        rtp.input.commonEpochPolicy !=
            MediaRtpCommonEpochPolicy::EarliestLockedSenderReportSourceTime ||
        rtp.input.streamAssociationMode !=
            association ||
        !rtp.input.rtcpCompositionMode ||
        *rtp.input.rtcpCompositionMode !=
            MediaRtcpCompositionMode::ReducedSizeRfc5506 ||
        !positive(rtp.input.identityEvidenceTimeoutNs) ||
        !rtp.input.requireSenderReports || !*rtp.input.requireSenderReports ||
        !positive(rtp.input.senderReportTimeoutNs) ||
        !positive(rtp.input.maximumExtrapolationNs) ||
        !rtp.input.clockLossPolicy ||
        !rtp.input.secondaryClockLossPolicy ||
        *rtp.input.identityEvidenceTimeoutNs !=
            *rtp.input.maximumExtrapolationNs ||
        !positive(rtp.input.maximumInterStreamClockOffsetSkewNs) ||
        !rtp.input.maximumSenderClockRateErrorPpm ||
        *rtp.input.maximumSenderClockRateErrorPpm <= 0 ||
        *rtp.input.maximumSenderClockRateErrorPpm >= 1'000'000 ||
        !positive(rtp.input.maximumSenderClockResidualNs) ||
        *rtp.input.senderReportTimeoutNs >= *rtp.input.maximumExtrapolationNs ||
        *rtp.input.maximumExtrapolationNs >= *plan.recovery.reacquisitionTimeoutNs ||
        *rtp.input.maximumInterStreamClockOffsetSkewNs >=
            *plan.recovery.hardDiscontinuityThresholdNs) {
        return invalid("RTP input association, RTCP, or sender report policy");
    }
    return ::media::Status::success();
}

template<class Plan> ::media::Status validateTsInput(const Plan& plan)
{
    if (plan.rtpInput || !plan.mpegTsInput || plan.demuxTimestampInput || plan.captureClock ||
        *plan.sourceClockMode != MediaAvSyncSourceClockMode::MpegTsPcr ||
        *plan.controlGenerationPolicy !=
            MediaControlGenerationPolicy::OptionalExactWhenPresent) {
        return invalid("MPEG-TS input clock contract");
    }
    const auto& ts = *plan.mpegTsInput;
    constexpr int MinimumAssignablePid = 0x0020;
    constexpr int NullPid = 0x1FFF;
    if (!positive(ts.programNumber) || *ts.programNumber > 0xFFFF ||
        !ts.programMapPid || *ts.programMapPid < MinimumAssignablePid || *ts.programMapPid >= NullPid ||
        !ts.videoPid || *ts.videoPid < MinimumAssignablePid || *ts.videoPid >= NullPid ||
        !ts.audioPid || *ts.audioPid < MinimumAssignablePid || *ts.audioPid >= NullPid ||
        !ts.pcrPid || *ts.pcrPid < MinimumAssignablePid || *ts.pcrPid >= NullPid ||
        *ts.programMapPid == *ts.videoPid || *ts.programMapPid == *ts.audioPid ||
        *ts.programMapPid == *ts.pcrPid ||
        *ts.videoPid == *ts.audioPid) {
        return invalid("MPEG-TS input selection");
    }
    return ::media::Status::success();
}

::media::Status validatePreparedDemuxEvidence(
    const MediaPreparedGenericInputPlan& prepared,
    const MediaPreparedGenericInputEvidence& evidence)
{
    const auto& video = evidence.firstVideo;
    const auto& audio = evidence.firstAudio;
    const auto noTimestamp = std::numeric_limits<std::int64_t>::min();
    const bool leadingCountMatchesBytes =
        (evidence.discardedLeadingVideoPackets == 0) ==
        (evidence.discardedLeadingVideoBytes == 0);
    const bool timedVideoCountMatchesBytes =
        (evidence.discardedTimedVideoPrefixPackets == 0) ==
        (evidence.discardedTimedVideoPrefixBytes == 0);
    const bool timedAudioCountMatchesBytes =
        (evidence.discardedTimedAudioPrefixPackets == 0) ==
        (evidence.discardedTimedAudioPrefixBytes == 0);
    if (video.streamIndex != prepared.videoStreamIndex ||
        audio.streamIndex != prepared.audioStreamIndex ||
        video.timeBase.num != prepared.videoTimeBase.num ||
        video.timeBase.den != prepared.videoTimeBase.den ||
        audio.timeBase.num != prepared.audioTimeBase.num ||
        audio.timeBase.den != prepared.audioTimeBase.den ||
        video.pts == noTimestamp || video.dts == noTimestamp ||
        audio.pts == noTimestamp || audio.dts == noTimestamp ||
        video.duration <= 0 || audio.duration <= 0 ||
        !leadingCountMatchesBytes || !timedVideoCountMatchesBytes ||
        !timedAudioCountMatchesBytes ||
        evidence.discardedLeadingVideoPackets >
            prepared.videoPacketCapacity ||
        evidence.discardedTimedVideoPrefixPackets >
            prepared.videoPacketCapacity -
                evidence.discardedLeadingVideoPackets ||
        evidence.discardedTimedAudioPrefixPackets >
            prepared.audioPacketCapacity ||
        evidence.discardedLeadingVideoBytes > prepared.videoByteCapacity ||
        evidence.discardedTimedVideoPrefixBytes >
            prepared.videoByteCapacity -
                evidence.discardedLeadingVideoBytes ||
        evidence.discardedTimedAudioPrefixBytes >
            prepared.audioByteCapacity ||
        evidence.discardedLeadingVideoPackets +
                evidence.discardedTimedVideoPrefixPackets >
            video.preparedReadOrdinal ||
        evidence.discardedTimedAudioPrefixPackets >
            audio.preparedReadOrdinal) {
        return invalid("prepared demux timestamp evidence");
    }

    auto videoPresentation = MediaRunningTime::checkedFromTicks(
        video.pts, video.timeBase.num, video.timeBase.den);
    auto audioPresentation = MediaRunningTime::checkedFromTicks(
        audio.pts, audio.timeBase.num, audio.timeBase.den);
    if (!videoPresentation || !audioPresentation) {
        return invalid("prepared demux timestamp evidence");
    }
    auto skew = videoPresentation.value() >= audioPresentation.value()
        ? videoPresentation.value().checkedSubtract(audioPresentation.value())
        : audioPresentation.value().checkedSubtract(videoPresentation.value());
    if (!skew || skew.value() > prepared.firstWindowMaximumSkew) {
        return invalid("prepared demux timestamp common window");
    }
    return ::media::Status::success();
}

template<class Plan> ::media::Status validateDemuxInput(const Plan& plan)
{
    if (plan.rtpInput || plan.mpegTsInput || !plan.demuxTimestampInput ||
        *plan.sourceClockMode != MediaAvSyncSourceClockMode::DemuxTimestamps ||
        *plan.controlGenerationPolicy !=
            MediaControlGenerationPolicy::RequiredExact) {
        return invalid("demux timestamp input clock contract");
    }
    const auto& demux = *plan.demuxTimestampInput;
    if (!demux.videoTimeBase.isKnown() || demux.videoTimeBase.num <= 0 ||
        demux.videoTimeBase.den <= 0 || !demux.audioTimeBase.isKnown() ||
        demux.audioTimeBase.num <= 0 || demux.audioTimeBase.den <= 0 ||
        !positive(demux.firstWindowMaximumSkewNs) ||
        !positive(demux.discontinuityThresholdNs) ||
        !positive(demux.initialGeneration) ||
        !demux.canonicalTargetEpochNs ||
        !demux.preparedInput || !demux.preparedEvidence ||
        !demux.preparedInput->validate() ||
        plan.startup.requireVideoKeyFrame != true ||
        demux.preparedInput->leadingVideoDisposition !=
            MediaPreparedLeadingVideoDisposition::
                DiscardUntimedNonKeyBeforeFirstTimedVideo ||
        demux.preparedInput->timedStartupPrefixDisposition !=
            MediaPreparedTimedStartupPrefixDisposition::
                DiscardEarlierCompleteTimedUntilCommonWindow ||
        demux.preparedInput->videoTimeBase.num != demux.videoTimeBase.num ||
        demux.preparedInput->videoTimeBase.den != demux.videoTimeBase.den ||
        demux.preparedInput->audioTimeBase.num != demux.audioTimeBase.num ||
        demux.preparedInput->audioTimeBase.den != demux.audioTimeBase.den ||
        demux.firstWindowMaximumSkewNs !=
            plan.startup.maximumInitialSkewNs ||
        demux.discontinuityThresholdNs !=
            plan.recovery.hardDiscontinuityThresholdNs) {
        return invalid("demux timestamp policy");
    }
    return validatePreparedDemuxEvidence(
        *demux.preparedInput, *demux.preparedEvidence);
}

::media::Status validateRtpOutput(const MediaAvSyncPlanView& plan)
{
    if (!plan.rtpOutput || plan.projectMpegTsOutput) {
        return invalid("separate RTP output authority");
    }
    const auto& rtp = *plan.rtpOutput;
    if (!validRtpOutputStream(rtp.videoOutput) ||
        !validRtpOutputStream(rtp.audioOutput) ||
        *rtp.videoOutput.ssrc == *rtp.audioOutput.ssrc ||
        *rtp.videoOutput.cname != *rtp.audioOutput.cname ||
        !rtp.output.useSharedNtpEpoch || !*rtp.output.useSharedNtpEpoch) {
        return invalid("RTP output identities, CNAME, or sender report policy");
    }
    return ::media::Status::success();
}

::media::Status validateProjectMpegTsOutput(const MediaAvSyncPlanView& plan)
{
    if (plan.rtpOutput || !plan.projectMpegTsOutput ||
        !plan.projectMpegTsOutput->outputMux ||
        !plan.projectMpegTsOutput->useSharedNtpEpoch) {
        return invalid("Project MPEG-TS output authority");
    }
    const auto transport =
        plan.projectMpegTsOutput->outputMux->parameters().transportKind;
    const bool requiresSharedNtpEpoch =
        transport == MediaOutputTransportKind::RtpAvp;
    if ((transport != MediaOutputTransportKind::UdpDatagrams &&
         transport != MediaOutputTransportKind::RtpAvp) ||
        *plan.projectMpegTsOutput->useSharedNtpEpoch !=
            requiresSharedNtpEpoch) {
        return invalid("Project MPEG-TS shared NTP epoch policy");
    }
    return ::media::Status::success();
}


::media::Status validateOutput(const MediaAvSyncPlanView& plan)
{
    if (plan.rtspPublication) {
        if (!plan.rtspPublication->valid() || plan.rtpOutput || plan.projectMpegTsOutput)
            return invalid("RTSP publication requires one output authority and a URL");
        return ::media::Status::success();
    }
    if (plan.rtpOutput.has_value() == plan.projectMpegTsOutput.has_value()) {
        return invalid("exactly one output authority");
    }
    return plan.rtpOutput
        ? validateRtpOutput(plan)
        : validateProjectMpegTsOutput(plan);
}

::media::Status validateScoped(const MediaAvSyncPlanView& plan, bool finalized)
{
    if (!plan.domainRole) return invalid("domainRole");
    const bool videoContribution = plan.members == MediaTranscodeStreamSet::VideoOnly &&
        plan.domainRole == MediaAvSyncDomainRole::SourceContribution &&
        plan.sourceClockMode == MediaAvSyncSourceClockMode::RtpSenderReports;
    if (plan.members != MediaTranscodeStreamSet::AudioVideo && !videoContribution)
        return invalid("planned domain members");
    if (*plan.domainRole == MediaAvSyncDomainRole::ContinuousOutput) {
        if (plan.sourceClockMode || plan.sourceLifecycle || plan.rtpInput ||
            plan.mpegTsInput || plan.demuxTimestampInput || plan.captureClock ||
            plan.audioServo != MediaAvSyncAudioServoPolicy{}) {
            return invalid("continuous output contains source clock or correction authority");
        }
        MediaAvSyncStartupPolicy outputStartup;
        outputStartup.requireVideoKeyFrame = plan.startup.requireVideoKeyFrame;
        outputStartup.outputLeadNs = plan.startup.outputLeadNs;
        if (plan.startup != outputStartup || !plan.startup.requireVideoKeyFrame ||
            !*plan.startup.requireVideoKeyFrame || !positive(plan.startup.outputLeadNs)) {
            return invalid("continuous output activation policy");
        }
        if (auto status = validateMasterClock(plan); !status) return status;
        if (plan.video.earlyHoldThresholdNs || plan.video.lateDisplayThresholdNs ||
            plan.video.dropThresholdNs || plan.video.allowRecoveryRepeat ||
            plan.video.maximumConsecutiveRecoveryActions || plan.video.gapPolicy ||
            plan.recovery.suspectThresholdNs || plan.recovery.hardDiscontinuityThresholdNs ||
            plan.recovery.reacquisitionTimeoutNs)
            return invalid("continuous output contains display or source recovery policy" );
        if (auto status = validateMetrics(plan); !status) return status;
        return validateOutput(plan);
    }
    if (*plan.domainRole != MediaAvSyncDomainRole::SharedSourceOutput &&
        *plan.domainRole != MediaAvSyncDomainRole::SourceContribution)
        return invalid("domainRole");
    const auto lifecycle = *plan.domainRole == MediaAvSyncDomainRole::SourceContribution
        ? MediaAvSourceLifecycleMode::PreserveActivatedOutput
        : MediaAvSourceLifecycleMode::FailSessionOnSourceLoss;
    if (!plan.sourceLifecycle || plan.sourceLifecycle->mode != lifecycle)
        return invalid("domain source lifecycle");
    if (*plan.domainRole == MediaAvSyncDomainRole::SourceContribution &&
        (plan.rtpOutput || plan.projectMpegTsOutput || plan.rtspPublication))
        return invalid("source domain contains output authority");
    if (auto status = validateShared(plan, finalized); !status) return status;
    if (auto status = MediaAvSyncPlanValidator::validateSourceClock(plan); !status) return status;
    return *plan.domainRole == MediaAvSyncDomainRole::SourceContribution
        ? ::media::Status::success() : validateOutput(plan);
}

template<class Plan> ::media::Status validateSourceClockFacts(const Plan& plan)
{
    const bool videoContribution = plan.members == MediaTranscodeStreamSet::VideoOnly &&
        plan.domainRole == MediaAvSyncDomainRole::SourceContribution &&
        plan.sourceClockMode == MediaAvSyncSourceClockMode::RtpSenderReports;
    if ((plan.members != MediaTranscodeStreamSet::AudioVideo && !videoContribution) ||
        !plan.sourceClockMode || !plan.controlGenerationPolicy ||
        !positive(plan.recovery.reacquisitionTimeoutNs) ||
        !positive(plan.recovery.hardDiscontinuityThresholdNs))
        return invalid("source clock prerequisites");
    if (plan.captureClock.has_value() != (*plan.sourceClockMode == MediaAvSyncSourceClockMode::CaptureMonotonic))
        return invalid("capture clock ownership");
    switch (*plan.sourceClockMode) {
    case MediaAvSyncSourceClockMode::CaptureMonotonic:
        if (plan.rtpInput || plan.mpegTsInput || plan.demuxTimestampInput ||
            plan.controlGenerationPolicy != MediaControlGenerationPolicy::RequiredExact ||
            plan.captureClock->videoTimeBase.num <= 0 || plan.captureClock->videoTimeBase.den <= 0 ||
            plan.captureClock->audioTimeBase.num <= 0 || plan.captureClock->audioTimeBase.den <= 0)
            return invalid("monotonic capture clock facts");
        return ::media::Status::success();
    case MediaAvSyncSourceClockMode::RtpSenderReports:
        return validateRtpInput(plan);
    case MediaAvSyncSourceClockMode::MpegTsPcr:
        return validateTsInput(plan);
    case MediaAvSyncSourceClockMode::DemuxTimestamps:
        return validateDemuxInput(plan);
    }
    return invalid("sourceClockMode");
}

} // namespace

::media::Status MediaAvSyncPlanValidator::validateSourceClock(const MediaAvSyncFixedPlan& plan)
{
    return validateSourceClockFacts(plan);
}

::media::Status MediaAvSyncPlanValidator::validateSourceClock(const MediaAvSyncPlanView& plan)
{
    return validateSourceClockFacts(plan);
}

::media::Status MediaAvSyncPlanValidator::validate(const MediaAvSyncPlanView& plan)
{
    return validateScoped(plan, true);
}

::media::Status MediaAvSyncPlanValidator::validatePolicy(
    const MediaAvSyncPlanView& plan)
{
    return validateScoped(plan, false);
}

::media::Status MediaAvSyncPlanValidator::validateRuntime(
    const MediaAvSyncPlanView& plan)
{
    if (plan.domainRole == MediaAvSyncDomainRole::ContinuousOutput)
        return validateScoped(plan, false);
    const bool commandLead = plan.audioServo.commandLeadNs.has_value();
    const bool compensation =
        plan.audioServo.compensationWindowNs.has_value();
    const bool frequency =
        plan.audioServo.frequencyFilterTimeConstantNs.has_value();
    if (commandLead != compensation || commandLead != frequency ||
        (plan.domainRole == MediaAvSyncDomainRole::SourceContribution &&
         plan.members == MediaTranscodeStreamSet::AudioVideo && !commandLead)) {
        return invalid("runtime audio correction timing product");
    }
    return commandLead ? validate(plan) : validatePolicy(plan);
}

::media::Status MediaAvSyncPlanValidator::validateDomain(
    const MediaAvSyncPlanView& plan, MediaAvSyncDomainRole expectedRole)
{
    if (plan.domainRole != expectedRole) return invalid("binding domain role");
    return validateRuntime(plan);
}

} // namespace media::ffmpeg::graph
