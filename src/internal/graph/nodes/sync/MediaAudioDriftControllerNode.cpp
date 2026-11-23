#include "internal/graph/nodes/sync/MediaAudioDriftControllerNode.h"

#include "internal/graph/runtime/buffer/MediaAudioCorrectionBuffer.h"
#include "internal/graph/runtime/buffer/MediaBoundCanonicalAudioBuffer.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/channel/MediaRequiredInputReader.h"
#include "internal/graph/runtime/channel/MediaAtomicOutputTransaction.h"
#include "internal/graph/model/MediaAtomicOutputPolicyContract.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"
#include "internal/graph/sync/MediaAudioDriftControllerState.h"
#include "internal/graph/sync/MediaCanonicalAudioSamplesBuffer.h"
#include "internal/graph/sync/lineage/MediaAudioLineageIdentities.h"

#include <array>
#include <sstream>
#include <span>

namespace media::ffmpeg::graph {

namespace {

::media::Result<MediaRunningTime> outputEndOnMaster(
    const MediaAudioPlaybackOrigin& origin,
    std::int64_t outputEnd)
{
    if (outputEnd < origin.epochOutputSampleIndex) {
        return ::media::Result<MediaRunningTime>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Audio drift output position precedes playback epoch"));
    }
    auto offset = MediaRunningTime::checkedFromTicks(
        outputEnd - origin.epochOutputSampleIndex, 1, origin.outputSampleRate);
    if (!offset) return offset;
    return origin.masterRelease.checkedAdd(offset.value());
}

::media::Result<MediaRunningTime> mapCanonicalToMaster(
    const MediaPlaybackEpoch& epoch,
    MediaRunningTime canonicalTime)
{
    auto fromStart = canonicalTime.checkedSubtract(epoch.sourceStart);
    if (!fromStart) return fromStart;
    return epoch.masterRelease.checkedAdd(fromStart.value());
}

bool isClosingOrOldGeneration(
    const MediaBoundCanonicalAudioBuffer& audio,
    const MediaAvEpochTransitionSnapshot& transition) noexcept
{
    if (transition.poisoned || !transition.playbackEpoch()) return false;
    const auto generation = audio.audioOrigin().generation;
    if (generation < transition.playbackEpoch()->generation) return true;
    return generation == transition.playbackEpoch()->generation &&
        (transition.readiness != MediaAvGenerationReadiness::Locked ||
         !transition.outputPermitted);
}

} // namespace

MediaAudioDriftControllerNode::MediaAudioDriftControllerNode(
    MediaNodeId nodeId,
    MediaAvSyncGroupKey groupKey)
    : FFmpegNodeRuntime(nodeId, staticKind(), "MediaAudioDriftControllerNode")
    , m_groupKey(std::move(groupKey))
    , m_state(std::make_shared<MediaAudioDriftControllerState>())
{
}

std::string_view MediaAudioDriftControllerNode::generationPurgeIdentity() noexcept
{
    return MediaAudioCorrectionGenerationIdentity;
}

std::shared_ptr<MediaAvGenerationPurgeTarget>
MediaAudioDriftControllerNode::generationPurgeTarget() const noexcept
{
    return m_state;
}

MediaAudioDriftControllerNode::~MediaAudioDriftControllerNode() = default;

MediaNodeKind MediaAudioDriftControllerNode::staticKind() noexcept
{
    return MediaNodeKind::AudioDriftController;
}

::media::Result<MediaAudioDriftMeasurement>
MediaAudioDriftControllerNode::measureCanonicalPosition(
    const MediaAudioPlaybackOrigin& origin,
    MediaRunningTime sourceEndOnMaster,
    MediaCanonicalAudioSampleInterval projectedOutput,
    std::uint64_t sequence)
{
    if (sequence == 0 || origin.generation == 0 ||
        origin.outputSampleRate <= 0 ||
        projectedOutput.sampleRate != origin.outputSampleRate ||
        projectedOutput.end <= projectedOutput.begin) {
        return ::media::Result<MediaAudioDriftMeasurement>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Audio drift measurement requires exact active lineage"));
    }
    auto outputEnd = outputEndOnMaster(origin, projectedOutput.end);
    if (!outputEnd) {
        return ::media::Result<MediaAudioDriftMeasurement>::failure(
            outputEnd.error());
    }
    auto phase = sourceEndOnMaster.checkedSubtract(outputEnd.value());
    if (!phase) {
        return ::media::Result<MediaAudioDriftMeasurement>::failure(phase.error());
    }
    return ::media::Result<MediaAudioDriftMeasurement>::success(
        MediaAudioDriftMeasurement{phase.value(), sourceEndOnMaster,
                                   origin.generation, sequence,
                                   projectedOutput.begin,
                                   origin.outputSampleRate});
}

::media::Status MediaAudioDriftControllerNode::start(
    MediaGraphExecutionContext& context)
{
    resetState();
    return FFmpegNodeRuntime::start(context);
}

::media::Status MediaAudioDriftControllerNode::stop(
    MediaGraphExecutionContext& context)
{
    resetState();
    return FFmpegNodeRuntime::stop(context);
}

::media::Status MediaAudioDriftControllerNode::finishExecution(
    MediaGraphExecutionContext& context) noexcept
{
    {
        auto stateLock = m_state->lock();
        m_state->pending.reset();
    }
    return FFmpegNodeRuntime::finishExecution(context);
}

void MediaAudioDriftControllerNode::abort(
    MediaGraphExecutionContext& context) noexcept
{
    resetState();
    FFmpegNodeRuntime::abort(context);
}

void MediaAudioDriftControllerNode::resetState() noexcept
{
    m_group.reset();
    m_state->resetForLifecycle();
}

::media::Status MediaAudioDriftControllerNode::configure(
    MediaGraphExecutionContext& context)
{
    if (m_group) return ::media::Status::success();
    auto runtime = context.findAvSyncGroup(m_groupKey);
    if (!runtime) {
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "Audio drift controller requires its registered sync group"));
    }
    m_group = std::move(runtime);
    return ::media::Status::success();
}

bool MediaAudioDriftControllerNode::pendingOutputIsCurrent(
    const MediaBufferRef& buffer) const noexcept
{
    return m_state->pendingOutputIsCurrent(buffer, std::nullopt);
}

::media::Status MediaAudioDriftControllerNode::stage(
    const MediaBufferRef& audio,
    const MediaAvActivatedOutputPermitReservation& activated,
    std::optional<MediaAvReacquisitionRequest>& reacquisition,
    std::optional<DriftSample>& sample)
{
    const auto* bound = dynamic_cast<const MediaBoundCanonicalAudioBuffer*>(
        audio.get());
    if (!bound || !m_group) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Audio drift controller requires trimmed bound canonical audio"));
    }
    if (!activated.activation.audioOrigin() ||
        *activated.activation.audioOrigin() != bound->audioOrigin()) {
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "Audio drift controller requires the exact active playback origin"));
    }
    if (auto observed = m_state->observe(bound->audioOrigin().generation);
        !observed) {
        return observed;
    }
    const auto& fragments = bound->media()->fragments();
    if (fragments.empty()) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Audio drift controller requires non-empty canonical fragments"));
    }
    auto sourceEnd = MediaRunningTime::checkedFromTicks(
        fragments.back().interval.end, 1,
        fragments.back().interval.sampleRate);
    if (!sourceEnd) return ::media::Status::failure(sourceEnd.error());
    auto sourceEndMaster = mapCanonicalToMaster(
        activated.activation.epoch(), sourceEnd.value());
    if (!sourceEndMaster) {
        return ::media::Status::failure(sourceEndMaster.error());
    }

    auto candidateProjection = m_state->projection;
    if (!candidateProjection) {
        auto created = MediaAudioSampleProjection::create(
            bound->audioOrigin().epochOutputSampleIndex,
            fragments.front().interval.sampleRate,
            bound->audioOrigin().outputSampleRate);
        if (!created) return ::media::Status::failure(created.error());
        candidateProjection = std::move(created).value();
    }
    MediaCanonicalAudioSampleInterval projected{};
    for (const auto& fragment : fragments) {
        if (!fragment.lineage ||
            fragment.lineage->generation != bound->audioOrigin().generation ||
            fragment.interval.sampleRate != candidateProjection->sourceSampleRate()) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Audio drift controller rejects changed lineage or source rate"));
        }
        auto interval = candidateProjection->append(
            fragment.interval.end - fragment.interval.begin);
        if (!interval) return ::media::Status::failure(interval.error());
        projected = interval.value();
    }
    auto measurement = measureCanonicalPosition(
        bound->audioOrigin(), sourceEndMaster.value(), projected,
        m_state->nextSequence);
    if (!measurement) return ::media::Status::failure(measurement.error());

    auto candidateServo = m_state->servo;
    if (!candidateServo) {
        const auto& plan = m_group->plan();
        if (!plan.sourceClockMode ||
            !plan.recovery.hardDiscontinuityThresholdNs) {
            return ::media::Status::failure(::media::ErrorInfo::notInitialized(
                "Audio drift controller requires complete planner servo policy"));
        }
        auto created = MediaAudioDriftServo::create(
            *plan.sourceClockMode, plan.audioServo,
            *plan.recovery.hardDiscontinuityThresholdNs,
            bound->audioOrigin().generation);
        if (!created) {
            return ::media::Status::failure(
                created.error().toErrorInfo());
        }
        candidateServo = std::move(created).value();
    }
    auto decision = candidateServo->update(measurement.value());
    if (!decision) {
        return ::media::Status::failure(
            decision.error().toErrorInfo());
    }
    if (decision.value().command() && mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State))
        sample.emplace(DriftSample{measurement.value(), decision.value()});
    MediaBufferRef correction;
    if (decision.value().kind() == MediaAudioServoDecisionKind::Apply) {
        correction = makeMediaBufferRef<MediaAudioCorrectionBuffer>(
            *decision.value().command());
    } else if (decision.value().kind() != MediaAudioServoDecisionKind::None) {
        const auto reason = decision.value().kind() ==
                MediaAudioServoDecisionKind::DropOldGeneration
            ? MediaAvReacquisitionReason::FutureGeneration
            : MediaAvReacquisitionReason::HardDiscontinuity;
        reacquisition = MediaAvReacquisitionRequest{
            decision.value().generation(), reason};
        return ::media::Status::success();
    }
    m_state->pending = MediaAudioDriftControllerState::PendingTransaction{
        audio, std::move(correction), std::move(*candidateServo),
        std::move(*candidateProjection), bound->audioOrigin(),
        m_state->nextSequence + 1};
    return ::media::Status::success();
}

void MediaAudioDriftControllerNode::logDriftSample(
    const MediaAudioDriftMeasurement& measurement,
    const MediaAudioServoDecision& decision) noexcept
try
{
    if (decision.kind() != MediaAudioServoDecisionKind::Apply ||
        !decision.command()) {
        return;
    }
    const auto& command = *decision.command();
    std::ostringstream out;
    out << "av_drift_trace generation=" << measurement.generation
        << " sequence=" << measurement.sequence
        << " source_master_ns=" << measurement.sourceEndOnMaster.nanoseconds()
        << " raw_phase_ns=" << measurement.phaseError.nanoseconds()
        << " filtered_phase_ns="
        << decision.filteredPhaseError().nanoseconds()
        << " filtered_frequency_ppm=" << decision.filteredFrequencyPpm()
        << " integral_ppm=" << decision.integralPpm()
        << " recovering=" << (decision.recovering() ? 1 : 0)
        << " stretch_ppm=" << command.stretchPpm()
        << " sample_delta=" << command.sampleDelta()
        << " compensation_distance=" << command.compensationDistance()
        << " effective_output_sample_index="
        << command.effectiveOutputSampleIndex();
    mediaGraphDiagnosticLog(
        MediaGraphDiagnosticLevel::State,
        MediaGraphDiagnosticPhase::RuntimeNode,
        out.str());
}
catch (...) {
    // Diagnostics must not interrupt a staged media transaction.
}

::media::Result<bool> MediaAudioDriftControllerNode::commitIfReady(
    MediaGraphExecutionContext& context)
{
    // A candidate never owns an epoch permit across a backpressured process call.
    // Publication always locks epoch -> lineage state -> output channels.
    auto activated = m_group->reserveActivatedOutput();
    if (!activated) {
        const auto transition = m_group->epochTransitionSnapshot();
        auto stateLock = m_state->lock();
        if (!m_state->pending) return ::media::Result<bool>::success(true);
        const auto* bound = dynamic_cast<const MediaBoundCanonicalAudioBuffer*>(
            m_state->pending->audio.get());
        if (bound && isClosingOrOldGeneration(*bound, transition))
            return ::media::Result<bool>::success(false);
        return ::media::Result<bool>::failure(activated.error());
    }
    auto stateLock = m_state->lock();
    if (!m_state->pending) return ::media::Result<bool>::success(true);
    const auto& origin = m_state->pending->origin;
    const auto& active = activated.value();
    if (!active.activation.audioOrigin() || *active.activation.audioOrigin() != origin) {
        return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
            "Audio drift candidate requires its exact active playback origin"));
    }
    if (auto valid = m_state->validateObservation(origin.generation); !valid)
        return ::media::Result<bool>::failure(valid.error());
    MediaChannel* audio = context.findOutputChannel(nodeId(), "audio");
    MediaChannel* correction = context.findOutputChannel(nodeId(), "correction");
    if (!audio || !correction) {
        return ::media::Result<bool>::failure(::media::ErrorInfo::notInitialized(
            "Audio drift controller requires explicit transactional outputs"));
    }
    const std::array<MediaBufferRef, 1> audioValues{m_state->pending->audio};
    const std::span<const MediaBufferRef> correctionValues =
        m_state->pending->correction
        ? std::span<const MediaBufferRef>(&m_state->pending->correction, 1)
        : std::span<const MediaBufferRef>{};
    const std::array<MediaAtomicOutputBatch, 2> batches{
        MediaAtomicOutputBatch{correction, correctionValues},
        MediaAtomicOutputBatch{audio, audioValues}};
    auto acquired = MediaAtomicOutputTransaction::acquire(
        "Audio drift controller", batches);
    if (!acquired) {
        return ::media::Result<bool>::failure(acquired.error());
    }
    if (!acquired.value()) return ::media::Result<bool>::success(false);
    if (auto committed = acquired.value()->commit(); !committed) {
        return ::media::Result<bool>::failure(committed.error());
    }
    m_state->servo = std::move(m_state->pending->servo);
    m_state->projection = std::move(m_state->pending->projection);
    m_state->origin = m_state->pending->origin;
    m_state->nextSequence = m_state->pending->nextSequence;
    m_state->pending.reset();
    return ::media::Result<bool>::success(true);
}

::media::Result<MediaNodeProcessResult>
MediaAudioDriftControllerNode::onProcess(MediaGraphExecutionContext& context)
{
    if (auto configured = configure(context); !configured) {
        return processProgress(configured);
    }

    bool hasPending = false;
    {
        auto stateLock = m_state->lock();
        if (m_state->generationDrained) return processWaiting();
        hasPending = m_state->pending.has_value();
    }
    if (hasPending) {
        auto committed = commitIfReady(context);
        if (!committed) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                committed.error());
        }
        return committed.value() ? processProgress() : processWaiting();
    }

    auto input = tryReadRequiredInput(
        context.findInputChannel(nodeId(), "audio"),
        "Audio drift controller", "audio");
    if (!input) {
        return ::media::Result<MediaNodeProcessResult>::failure(input.error());
    }
    if (!input.value()) return processWaiting();
    if (const auto* control = dynamic_cast<const MediaControlBuffer*>(
            input.value()->get())) {
        if (control->controlKind() == MediaControlBufferKind::Unknown) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Audio drift controller rejects unknown control"));
        }
        auto stateLock = m_state->lock();
        if (auto authorized = m_state->authorizeRetainedControl(
                *input.value()); !authorized) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                authorized.error());
        }
        const auto endGeneration = mediaEndGeneration(*input.value());
        if (!endGeneration) return processProgress(::media::Status::failure(endGeneration.error()));
        if (endGeneration.value()) {
            if (!m_state->synchronized()) return processProgress(::media::Status::failure(
                ::media::ErrorInfo::invalidArgument("Generation drain requires synchronized audio correction")));
            const auto* audio = context.findOutputChannel(nodeId(), "audio");
            const auto* correction = context.findOutputChannel(nodeId(), "correction");
            if (!audio || !correction || !MediaAtomicOutputPolicyContract::accepts(audio->policy()) ||
                !MediaAtomicOutputPolicyContract::accepts(correction->policy()))
                return processProgress(::media::Status::failure(::media::ErrorInfo::invalidArgument(
                    "Generation drain requires the planned atomic audio/correction outputs")));
            m_state->generationDrained = true;
            return processProgress(broadcastControlToAllOutputs(context, *input.value()));
        }
        auto status = emitOutput(context, "audio", *input.value());
        return control->controlKind() == MediaControlBufferKind::Eof ||
                       control->controlKind() == MediaControlBufferKind::Abort
            ? processFinished(std::move(status))
            : processProgress(std::move(status));
    }

    const auto* bound = dynamic_cast<const MediaBoundCanonicalAudioBuffer*>(
        input.value()->get());
    if (!bound) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Audio drift controller requires trimmed bound canonical audio"));
    }
    std::optional<MediaAvReacquisitionRequest> reacquisition;
    std::optional<DriftSample> sample;
    {
        auto activated = m_group->reserveActivatedOutput();
        if (!activated) {
            const auto transition = m_group->epochTransitionSnapshot();
            if (isClosingOrOldGeneration(*bound, transition)) {
                return processProgress();
            }
            return ::media::Result<MediaNodeProcessResult>::failure(
                activated.error());
        }
        auto stateLock = m_state->lock();
        if (m_state->pending) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Audio drift controller cannot replace a pending transaction"));
        }
        if (auto staged = stage(*input.value(), activated.value(), reacquisition, sample);
            !staged) {
            return ::media::Result<MediaNodeProcessResult>::failure(staged.error());
        }
    }
    if (sample) logDriftSample(sample->measurement, sample->decision);
    if (reacquisition) {
        auto requested = m_group->requestReacquisition(*reacquisition);
        if (!requested)
            return ::media::Result<MediaNodeProcessResult>::failure(requested.error());
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::cancelled(
                "Audio drift controller requested epoch reacquisition"));
    }
    auto committed = commitIfReady(context);
    if (!committed) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            committed.error());
    }
    return committed.value() ? processProgress() : processWaiting();
}

} // namespace media::ffmpeg::graph
