#include "internal/graph/sync/MediaAvReacquisitionCoordinator.h"
#include <limits>

namespace media::ffmpeg::graph {
namespace {
::media::Status invalidDrain(const char* text)
{ return ::media::Status::failure(::media::ErrorInfo::invalidArgument(text)); }
bool validMember(const MediaAvSourceDrainMember& member)
{
    // Ingress trackers start at zero; playback/clock-group nonzero rules do not
    // apply to this independently validated protocol identity.
    return member.observedAtNs >= 0 &&
        member.closeDeadlineNs > member.observedAtNs &&
        (member.reason == MediaAvSourceCloseReason::SenderLeft ||
         member.reason == MediaAvSourceCloseReason::GroupClose);
}
bool sameMember(const MediaAvSourceDrainMember& left, const MediaAvSourceDrainMember& right)
{ return left.ingressGeneration == right.ingressGeneration && left.ssrc == right.ssrc; }
}

std::optional<MediaAvScheduledDrain>
MediaAvGenerationArbitrationReservation::scheduledDrain() const noexcept
{
    return m_activationLock.owns_lock() ? m_owner->m_scheduledDrain : std::nullopt;
}

::media::Status MediaAvGenerationArbitrationReservation::requestScheduledDrain()
{
    if (!m_activationLock.owns_lock() || !m_owner || m_owner->m_scheduledDrain ||
        m_owner->m_lifecycle.mode != MediaAvSourceLifecycleMode::FailSessionOnSourceLoss ||
        m_owner->m_transitionService->members() != MediaTranscodeStreamSet::AudioVideo)
        return invalidDrain("Scheduled drain requires one live shared A/V output reservation");
    if (m_epoch.poisoned || m_reacquisition.phase == MediaAvReacquisitionPhase::Aborted)
        return ::media::Status::failure(::media::ErrorInfo::cancelled(
            "Scheduled drain cannot retire an aborted output"));

    const auto* epoch = m_epoch.playbackEpoch();
    using Stage = MediaAvScheduledDrainStage;
    if (!epoch) {
        if (m_reacquisition.phase != MediaAvReacquisitionPhase::Inactive ||
            m_epoch.readiness != MediaAvGenerationReadiness::Acquiring)
            return invalidDrain("Scheduled drain has no consistent initial epoch");
        m_owner->m_scheduledDrain = MediaAvScheduledDrain{Stage::BeforeActivation, std::nullopt};
        return ::media::Status::success();
    }
    const auto generation = epoch->generation;
    auto classified = classifyMediaAvGenerationEvidence(m_reacquisition, m_epoch, generation);
    if (!classified) return ::media::Status::failure(classified.error());
    if (classified.value() == MediaAvGenerationEvidenceDisposition::Retired) {
        if (m_reacquisition.reason != MediaAvReacquisitionReason::SourceDrained)
            return ::media::Status::failure(::media::ErrorInfo::cancelled(
                "Scheduled output generation " + std::to_string(generation) +
                " was revoked without a submitted source fence"));
        // SourceDrained is admitted only after the sender verifies its ledger.
        const auto stage = m_reacquisition.phase == MediaAvReacquisitionPhase::Purging
            ? Stage::SourceFence : Stage::SourceRetired;
        m_owner->m_scheduledDrain = MediaAvScheduledDrain{stage, generation};
        return ::media::Status::success();
    }
    if (!m_epoch.outputPermitted || classified.value() != MediaAvGenerationEvidenceDisposition::Target)
        return invalidDrain("Scheduled drain lacks an active output generation");
    const auto closing = m_owner->m_transitionService->sourceDrainSnapshot();
    if (closing && closing->request.playbackGeneration != generation)
        return invalidDrain("Scheduled drain and closing source generations differ");
    m_owner->m_scheduledDrain = MediaAvScheduledDrain{
        closing ? Stage::SourceFence : Stage::OrderedEof, generation};
    return ::media::Status::success();
}

::media::Status MediaAvEpochTransitionService::beginSourceDrain(MediaAvSourceDrainRequest request)
{
    auto lock = acquireTransitionLock();
    if (m_firstError) return ::media::Status::failure(*m_firstError);
    if (m_aborted || !m_coordinator || m_readiness != MediaAvGenerationReadiness::Locked ||
        !m_activation || request.playbackGeneration != m_activation->epoch().generation ||
        request.playbackGeneration == std::numeric_limits<std::uint64_t>::max() ||
        !outputPermittedLocked(request.playbackGeneration))
        return invalidDrain("Source drain requires the exact live activated source generation");
    if (request.audio.has_value() != (m_members == MediaTranscodeStreamSet::AudioVideo) ||
        !validMember(request.video) || (request.audio && !validMember(*request.audio)) ||
        (request.video.reason != MediaAvSourceCloseReason::SenderLeft &&
         (!request.audio || request.audio->reason != MediaAvSourceCloseReason::SenderLeft)))
        return invalidDrain("Source drain requires complete member mapping and a sender departure");
    if (m_sourceDrain) {
        if (m_sourceDrain->request.playbackGeneration != request.playbackGeneration ||
            !sameMember(m_sourceDrain->request.video, request.video) ||
            (request.audio && !sameMember(*m_sourceDrain->request.audio, *request.audio)))
            return invalidDrain("Source drain cannot replace an active closing generation or member");
        return ::media::Status::success(); // Repeated BYE never renews a deadline.
    }
    m_sourceDrain.emplace(MediaAvSourceDrainSnapshot{request, {},
        request.audio ? std::optional(MediaAvSourceDrainMemberProgress{}) : std::nullopt});
    return ::media::Status::success();
}

::media::Status MediaAvEpochTransitionService::sealSourceDrainInput(
    std::uint64_t generation, MediaStreamKind stream, std::uint64_t ingressGeneration,
    std::uint64_t acceptedFrontier)
{
    auto lock = acquireTransitionLock();
    if (m_firstError) return ::media::Status::failure(*m_firstError);
    if (m_aborted || !m_sourceDrain || m_sourceDrain->request.playbackGeneration != generation ||
        !outputPermittedLocked(generation)) return invalidDrain("Source input seal lacks its live closing generation");
    MediaAvSourceDrainMemberProgress* progress = nullptr;
    const MediaAvSourceDrainMember* member = nullptr;
    if (stream == MediaStreamKind::Video) { progress = &m_sourceDrain->video; member = &m_sourceDrain->request.video; }
    else if (stream == MediaStreamKind::Audio && m_sourceDrain->audio) {
        progress = &*m_sourceDrain->audio; member = &*m_sourceDrain->request.audio;
    }
    if (!member || member->ingressGeneration != ingressGeneration)
        return invalidDrain("Source input seal has an unmatched member ingress generation");
    if (progress->acceptedFrontier && *progress->acceptedFrontier != acceptedFrontier)
        return invalidDrain("Source input seal cannot change its accepted frontier");
    progress->acceptedFrontier = acceptedFrontier;
    return ::media::Status::success();
}

::media::Result<bool> MediaAvEpochTransitionService::acknowledgeSourceDrained(
    std::uint64_t generation, MediaStreamKind stream)
{
    using Result = ::media::Result<bool>;
    auto lock = acquireTransitionLock();
    if (m_firstError) return Result::failure(*m_firstError);
    if (m_aborted || !m_sourceDrain || m_sourceDrain->request.playbackGeneration != generation ||
        !outputPermittedLocked(generation)) return Result::failure(::media::ErrorInfo::invalidArgument(
            "Source drain acknowledgement lacks its live closing generation"));
    auto* progress = stream == MediaStreamKind::Video ? &m_sourceDrain->video :
        stream == MediaStreamKind::Audio && m_sourceDrain->audio ? &*m_sourceDrain->audio : nullptr;
    if (!progress || !progress->acceptedFrontier) return Result::failure(::media::ErrorInfo::invalidArgument(
        "Source drain acknowledgement must follow the exact member input seal"));
    progress->drained = true;
    return Result::success(m_sourceDrain->complete());
}

::media::Status MediaAvEpochTransitionService::acknowledgeSubmittedSourceDrain(std::uint64_t generation)
{
    auto lock = acquireTransitionLock();
    if (m_firstError) return ::media::Status::failure(*m_firstError);
    if (m_aborted || !outputPermittedLocked(generation) || !m_sourceDrain ||
        m_sourceDrain->request.playbackGeneration != generation ||
        !m_sourceDrain->video.acceptedFrontier || !m_sourceDrain->audio ||
        !m_sourceDrain->audio->acceptedFrontier)
        return invalidDrain("Submitted A/V drain requires both sealed members of the active generation");
    m_sourceDrain->video.drained = true;
    m_sourceDrain->audio->drained = true;
    return ::media::Status::success();
}

std::optional<MediaAvSourceDrainSnapshot> MediaAvEpochTransitionService::sourceDrainSnapshot() const noexcept
{
    auto lock = acquirePermitLock();
    return m_sourceDrain;
}
} // namespace media::ffmpeg::graph
