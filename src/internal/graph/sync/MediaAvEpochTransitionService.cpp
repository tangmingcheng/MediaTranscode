#include "internal/graph/sync/MediaAvEpochTransitionService.h"

#include <utility>

namespace media::ffmpeg::graph {

MediaAvOutputPermitCommitReservation::
    MediaAvOutputPermitCommitReservation(
        std::shared_lock<std::shared_mutex> lock) noexcept
    : m_lock(std::move(lock))
{
}

std::shared_lock<std::shared_mutex> MediaAvEpochTransitionService::acquirePermitLock() const
{
    std::lock_guard admission(m_admission);
    return std::shared_lock(m_epochAccess);
}

std::unique_lock<std::shared_mutex> MediaAvEpochTransitionService::acquireTransitionLock() const
{
    // Close admission while outstanding permits drain. Their release never needs admission.
    std::lock_guard admission(m_admission);
    return std::unique_lock(m_epochAccess);
}

// Activation entry points are intentionally private to the runtime capability.

MediaAvEpochTransitionService::MediaAvEpochTransitionService(
    std::optional<MediaAvGenerationTransitionCoordinator> coordinator,
    MediaTranscodeStreamSet members)
    : m_coordinator(std::move(coordinator)), m_members(members)
{
}

::media::Result<std::shared_ptr<MediaAvEpochTransitionService>>
MediaAvEpochTransitionService::create(
    MediaAvGenerationTransitionPlan plan, MediaTranscodeStreamSet members)
{
    if (members != MediaTranscodeStreamSet::AudioVideo && members != MediaTranscodeStreamSet::VideoOnly)
        return ::media::Result<std::shared_ptr<MediaAvEpochTransitionService>>::failure(
            ::media::ErrorInfo::invalidArgument("Epoch service requires planned stream members"));
    auto coordinator = MediaAvGenerationTransitionCoordinator::create(
        std::move(plan));
    if (!coordinator) {
        return ::media::Result<std::shared_ptr<MediaAvEpochTransitionService>>::failure(
            coordinator.error());
    }
    return ::media::Result<std::shared_ptr<MediaAvEpochTransitionService>>::success(
        std::shared_ptr<MediaAvEpochTransitionService>(
            new MediaAvEpochTransitionService(
                std::move(coordinator).value(), members)));
}

::media::Result<std::shared_ptr<MediaAvEpochTransitionService>>
MediaAvEpochTransitionService::createInitialOnly(MediaTranscodeStreamSet members)
{
    using Result = ::media::Result<std::shared_ptr<MediaAvEpochTransitionService>>;
    if (members != MediaTranscodeStreamSet::AudioVideo)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Continuous output requires planned audio and video"));
    return Result::success(std::shared_ptr<MediaAvEpochTransitionService>(
        new MediaAvEpochTransitionService(std::nullopt, members)));
}

bool MediaAvEpochTransitionService::outputPermittedLocked(
    std::uint64_t generation) const noexcept
{
    return !m_aborted && !m_firstError && m_activation &&
        m_readiness == MediaAvGenerationReadiness::Locked &&
        m_activation->epoch().generation == generation &&
        (!m_coordinator || m_coordinator->outputPermitted(generation));
}

::media::Status MediaAvEpochTransitionService::activateInitial(
    MediaPlaybackActivation activation)
{
    if (activation.members() != m_members)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Epoch activation cannot change planned members"));
    const auto& epoch = activation.epoch();
    auto lock = acquireTransitionLock();
    if (m_firstError) {
        return ::media::Status::failure(*m_firstError);
    }
    if (m_activation ||
        m_readiness != MediaAvGenerationReadiness::Acquiring) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Initial epoch activation requires an acquiring empty service"));
    }
    if (m_coordinator) {
        auto permitted = m_coordinator->permitInitial(epoch.generation);
        if (!permitted) return permitted;
    }
    m_activation = std::move(activation);
    m_completedTransitionSequence.reset();
    m_readiness = MediaAvGenerationReadiness::Locked;
    return ::media::Status::success();
}

::media::Result<MediaAvGenerationPurge>
MediaAvEpochTransitionService::beginReacquisition(
    MediaAvTransitionOrigin origin,
    std::uint64_t nextGeneration)
{
    auto lock = acquireTransitionLock();
    if (m_firstError) {
        return ::media::Result<MediaAvGenerationPurge>::failure(
            *m_firstError);
    }
    if (!m_coordinator) {
        return ::media::Result<MediaAvGenerationPurge>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Initial-only output domain rejects reacquisition"));
    }
    const bool unpublished = std::holds_alternative<MediaAvUnpublishedAcquisition>(origin);
    if (m_readiness != (unpublished ? MediaAvGenerationReadiness::Acquiring
                                   : MediaAvGenerationReadiness::Locked)) {
        return ::media::Result<MediaAvGenerationPurge>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Reacquisition requires a locked generation"));
    }
    auto purge = m_coordinator->begin(std::move(origin), nextGeneration);
    if (!purge) return purge;
    m_sourceDrain.reset();
    m_readiness = MediaAvGenerationReadiness::Reacquire;
    return purge;
}

::media::Result<bool> MediaAvEpochTransitionService::acknowledge(
    MediaAvGenerationAcknowledgement acknowledgement)
{
    auto lock = acquireTransitionLock();
    if (m_firstError) {
        return ::media::Result<bool>::failure(*m_firstError);
    }
    if (!m_coordinator || m_readiness != MediaAvGenerationReadiness::Reacquire) {
        return ::media::Result<bool>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Generation acknowledgement requires reacquisition"));
    }
    auto acknowledged = m_coordinator->acknowledge(
        std::move(acknowledgement));
    if (!acknowledged) {
        auto failed = failLocked(acknowledged.error());
        return ::media::Result<bool>::failure(failed.error());
    }
    if (acknowledged.value()) {
        m_readiness = MediaAvGenerationReadiness::Acquiring;
    }
    return acknowledged;
}

::media::Status MediaAvEpochTransitionService::pollTransitionTimeout(
    MediaRunningTime elapsedSinceBegin)
{
    auto lock = acquireTransitionLock();
    if (m_firstError) {
        return ::media::Status::failure(*m_firstError);
    }
    if (!m_coordinator || m_readiness != MediaAvGenerationReadiness::Reacquire) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Generation timeout polling requires reacquisition"));
    }
    auto status = m_coordinator->checkTimeout(elapsedSinceBegin);
    if (!status) {
        return failLocked(status.error());
    }
    return status;
}

::media::Status MediaAvEpochTransitionService::activateNextAfter(
    std::uint64_t completedTransitionSequence,
    MediaPlaybackActivation activation)
{
    if (activation.members() != m_members)
        return failReacquisition(::media::ErrorInfo::invalidArgument(
            "Epoch activation cannot change planned members"));
    const auto& epoch = activation.epoch();
    auto lock = acquireTransitionLock();
    if (m_firstError) {
        return ::media::Status::failure(*m_firstError);
    }
    if (!m_coordinator) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Initial-only output domain rejects next epoch activation"));
    }
    if (m_readiness != MediaAvGenerationReadiness::Acquiring || !m_activation ||
        epoch.generation <= m_activation->epoch().generation) {
        return failLocked(::media::ErrorInfo::invalidArgument(
            "Next epoch activation requires a completed newer generation"));
    }
    auto published = m_coordinator->publishCompletedGeneration(
        completedTransitionSequence, epoch.generation);
    if (!published) return failLocked(published.error());
    m_activation = std::move(activation);
    m_completedTransitionSequence = completedTransitionSequence;
    m_readiness = MediaAvGenerationReadiness::Locked;
    return ::media::Status::success();
}

::media::Status MediaAvEpochTransitionService::failReacquisition(
    ::media::ErrorInfo error)
{
    auto lock = acquireTransitionLock();
    return failLocked(std::move(error));
}

::media::Status MediaAvEpochTransitionService::failLocked(
    ::media::ErrorInfo error)
{
    if (!m_firstError) {
        m_firstError = std::move(error);
    }
    m_aborted = true;
    m_sourceDrain.reset();
    if (m_coordinator) m_coordinator->abort();
    m_readiness = MediaAvGenerationReadiness::Reacquire;
    return ::media::Status::failure(*m_firstError);
}

void MediaAvEpochTransitionService::abort() noexcept
{
    auto lock = acquireTransitionLock();
    m_aborted = true;
    m_sourceDrain.reset();
    if (m_coordinator) m_coordinator->abort();
    m_readiness = MediaAvGenerationReadiness::Reacquire;
}

MediaAvEpochTransitionSnapshot
MediaAvEpochTransitionService::snapshot() const noexcept
{
    auto lock = acquirePermitLock();
    const std::uint64_t generation = m_activation ? m_activation->epoch().generation : 0;
    return MediaAvEpochTransitionSnapshot{
        m_readiness,
        m_activation,
        outputPermittedLocked(generation),
        m_aborted || (m_coordinator && m_coordinator->poisoned()),
        m_completedTransitionSequence};
}

::media::Result<MediaAvOutputPermitCommitReservation>
MediaAvEpochTransitionService::reserveOutputCommit(
    std::uint64_t generation) const
{
    auto lock = acquirePermitLock();
    if (m_firstError || m_readiness != MediaAvGenerationReadiness::Locked ||
        !m_activation || m_activation->epoch().generation != generation ||
        !outputPermittedLocked(generation)) {
        return ::media::Result<
            MediaAvOutputPermitCommitReservation>::failure(
                ::media::ErrorInfo::cancelled(
                    "A/V output commit requires the exact open generation permit"));
    }
    return ::media::Result<MediaAvOutputPermitCommitReservation>::success(
        MediaAvOutputPermitCommitReservation(std::move(lock)));
}

::media::Result<MediaAvActivatedOutputPermitReservation>
MediaAvEpochTransitionService::reserveActivatedOutput() const
{
    auto lock = acquirePermitLock();
    if (m_firstError || m_readiness != MediaAvGenerationReadiness::Locked ||
        !m_activation ||
        !outputPermittedLocked(m_activation->epoch().generation)) {
        return ::media::Result<
            MediaAvActivatedOutputPermitReservation>::failure(
                ::media::ErrorInfo::cancelled(
                    "A/V output activation requires the exact locked generation"));
    }
    return ::media::Result<
        MediaAvActivatedOutputPermitReservation>::success(
            MediaAvActivatedOutputPermitReservation{
                *m_activation, m_completedTransitionSequence,
                MediaAvOutputPermitCommitReservation(std::move(lock))});
}

const MediaAvGenerationTransitionPlan*
MediaAvEpochTransitionService::transitionPlan() const noexcept
{
    return m_coordinator ? &m_coordinator->m_plan : nullptr;
}

} // namespace media::ffmpeg::graph
