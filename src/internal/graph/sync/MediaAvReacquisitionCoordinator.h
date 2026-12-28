#pragma once

#include "internal/graph/sync/MediaAvEpochTransitionService.h"
#include "internal/graph/planner/avsync/MediaAvSourceLifecyclePlan.h"
#include "internal/graph/sync/MediaAvGenerationParticipantGroup.h"
#include "internal/graph/sync/MediaAvReacquisitionRequest.h"
#include "internal/graph/sync/MediaAvSyncGroupKey.h"
#include "internal/graph/sync/MediaAvStartupReleaseKind.h"
#include "internal/graph/time/MediaMasterClock.h"

#include <cstdint>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace media::ffmpeg::graph {

class MediaAvReacquisitionCoordinator;
class MediaAvSyncGroupRuntime;
class MediaNodeWakeup;
struct MediaAvReacquisitionCoordinatorTestAccess;

class MediaAvStartupReleasePublicationReservation final {
public:
    MediaAvStartupReleasePublicationReservation(
        MediaAvStartupReleasePublicationReservation&& other) noexcept;
    MediaAvStartupReleasePublicationReservation& operator=(
        MediaAvStartupReleasePublicationReservation&& other) noexcept;
    MediaAvStartupReleasePublicationReservation(
        const MediaAvStartupReleasePublicationReservation&) = delete;
    MediaAvStartupReleasePublicationReservation& operator=(
        const MediaAvStartupReleasePublicationReservation&) = delete;
    ~MediaAvStartupReleasePublicationReservation() = default;

    MediaAvStartupReleaseDisposition disposition() const noexcept;
    void completePublished() noexcept;

private:
    friend class MediaAvReacquisitionCoordinator;
    friend class MediaAvSyncGroupRuntime;

    MediaAvStartupReleasePublicationReservation(
        std::shared_ptr<MediaAvReacquisitionCoordinator> owner,
        MediaAvStartupReleaseDisposition disposition,
        std::unique_lock<std::mutex> publicationLock) noexcept;

    std::shared_ptr<MediaAvReacquisitionCoordinator> m_owner;
    MediaAvStartupReleaseDisposition m_disposition =
        MediaAvStartupReleaseDisposition::Reject;
    std::unique_lock<std::mutex> m_publicationLock;
};

class MediaAvReacquisitionActivationReservation final {
public:
    MediaAvReacquisitionActivationReservation(
        MediaAvReacquisitionActivationReservation&& other) noexcept;
    MediaAvReacquisitionActivationReservation& operator=(
        MediaAvReacquisitionActivationReservation&& other) noexcept;
    MediaAvReacquisitionActivationReservation(
        const MediaAvReacquisitionActivationReservation&) = delete;
    MediaAvReacquisitionActivationReservation& operator=(
        const MediaAvReacquisitionActivationReservation&) = delete;
    ~MediaAvReacquisitionActivationReservation();

    ::media::Status authorizePublication();
    ::media::Status finalizePublication();
    void completePublished() noexcept;
    void abandon() noexcept;

private:
    friend class MediaAvReacquisitionCoordinator;

    MediaAvReacquisitionActivationReservation(
        std::shared_ptr<MediaAvReacquisitionCoordinator> owner,
        std::uint64_t generation,
        std::uint64_t transitionSequence,
        std::unique_lock<std::mutex> activationLock) noexcept;

    std::shared_ptr<MediaAvReacquisitionCoordinator> m_owner;
    std::uint64_t m_generation = 0;
    std::uint64_t m_transitionSequence = 0;
    std::unique_lock<std::mutex> m_activationLock;
    bool m_authorized = false;
    bool m_finalized = false;
    bool m_completed = false;
};

enum class MediaAvReacquisitionPhase : std::uint8_t {
    Inactive = 0,
    Purging = 1,
    Acquiring = 2,
    ReadyForActivation = 3,
    Aborted = 4,
    Activating = 5,
    Publishing = 6
};

struct MediaAvSourceClockEvidence final {
    std::uint64_t generation;
    std::uint64_t revision;
    MediaRunningTime acceptedAt;
};

struct MediaAvReacquisitionSnapshot final {
    MediaAvReacquisitionPhase phase;
    std::optional<MediaAvGenerationPurge> transition;
    std::optional<MediaAvReacquisitionReason> reason;
};

enum class MediaAvGenerationEvidenceDisposition : std::uint8_t {
    Retired,
    Target,
    Future
};

::media::Result<MediaAvGenerationEvidenceDisposition>
classifyMediaAvGenerationEvidence(
    const MediaAvReacquisitionSnapshot& reacquisition,
    const MediaAvEpochTransitionSnapshot& epoch,
    std::uint64_t generation);

class MediaAvGenerationPublicationReservation final {
public:
    MediaAvGenerationPublicationReservation(
        MediaAvGenerationPublicationReservation&&) noexcept = default;
    MediaAvGenerationPublicationReservation& operator=(
        MediaAvGenerationPublicationReservation&&) noexcept = default;
    MediaAvGenerationPublicationReservation(
        const MediaAvGenerationPublicationReservation&) = delete;
    MediaAvGenerationPublicationReservation& operator=(
        const MediaAvGenerationPublicationReservation&) = delete;
    ~MediaAvGenerationPublicationReservation() = default;

private:
    friend class MediaAvGenerationArbitrationReservation;

    MediaAvGenerationPublicationReservation(
        std::shared_ptr<MediaAvReacquisitionCoordinator> owner,
        std::unique_lock<std::mutex> activationLock) noexcept;

    std::shared_ptr<MediaAvReacquisitionCoordinator> m_owner;
    std::unique_lock<std::mutex> m_activationLock;
};

// One terminal decision per shared output, serialized with source departure,
// activation and purge. An unpublished output has no generation to close.
enum class MediaAvScheduledDrainStage { BeforeActivation, OrderedEof, SourceFence, SourceRetired };
struct MediaAvScheduledDrain final {
    MediaAvScheduledDrainStage stage;
    std::optional<std::uint64_t> generation;
};

class MediaAvGenerationArbitrationReservation final {
public:
    MediaAvGenerationArbitrationReservation(
        MediaAvGenerationArbitrationReservation&&) noexcept = default;
    MediaAvGenerationArbitrationReservation& operator=(
        MediaAvGenerationArbitrationReservation&&) noexcept = default;
    MediaAvGenerationArbitrationReservation(
        const MediaAvGenerationArbitrationReservation&) = delete;
    MediaAvGenerationArbitrationReservation& operator=(
        const MediaAvGenerationArbitrationReservation&) = delete;
    ~MediaAvGenerationArbitrationReservation() = default;

    const MediaAvReacquisitionSnapshot& reacquisition() const noexcept
    {
        return m_reacquisition;
    }
    const MediaAvEpochTransitionSnapshot& epoch() const noexcept
    {
        return m_epoch;
    }
    ::media::Status requestScheduledDrain();
    std::optional<MediaAvScheduledDrain> scheduledDrain() const noexcept;
    MediaAvGenerationPublicationReservation
    retainPublicationAuthority() && noexcept;

private:
    friend class MediaAvReacquisitionCoordinator;

    MediaAvGenerationArbitrationReservation(
        std::shared_ptr<MediaAvReacquisitionCoordinator> owner,
        MediaAvReacquisitionSnapshot reacquisition,
        MediaAvEpochTransitionSnapshot epoch,
        std::unique_lock<std::mutex> activationLock) noexcept;

    std::shared_ptr<MediaAvReacquisitionCoordinator> m_owner;
    MediaAvReacquisitionSnapshot m_reacquisition;
    MediaAvEpochTransitionSnapshot m_epoch;
    std::unique_lock<std::mutex> m_activationLock;
};

class MediaAvReacquisitionCoordinator final
    : public std::enable_shared_from_this<MediaAvReacquisitionCoordinator> {
public:
    static ::media::Result<std::shared_ptr<MediaAvReacquisitionCoordinator>>
    create(MediaAvSyncGroupKey groupKey,
           std::shared_ptr<MediaAvEpochTransitionService> transition,
           std::shared_ptr<MediaMasterClock> clock,
           std::vector<MediaAvGenerationParticipantGroup> participants,
           std::vector<std::shared_ptr<MediaNodeWakeup>> domainWakeups,
           MediaAvSourceLifecyclePlan lifecycle,
           std::weak_ptr<const MediaAvSyncGroupRuntime> output);

    bool preservesActivatedOutput() const noexcept;
    ::media::Status observeClockEvidence(std::uint64_t generation, std::uint64_t revision);
    std::optional<MediaAvSourceClockEvidence> clockEvidence() const noexcept;
    ::media::Status request(MediaAvReacquisitionRequest request);
    ::media::Status pollTimeout();
    ::media::Result<std::optional<MediaRunningTime>> progressPurge();
    MediaAvReacquisitionSnapshot snapshot() const noexcept;
    MediaAvGenerationArbitrationReservation
    reserveGenerationArbitration();
    MediaAvStartupReleaseDisposition classifyRelease(
        MediaAvStartupReleaseKind kind,
        std::uint64_t generation,
        std::optional<std::uint64_t> transitionSequence) const noexcept;
    MediaAvStartupReleasePublicationReservation reserveReleasePublication(
        MediaAvStartupReleaseKind kind,
        std::uint64_t generation,
        std::optional<std::uint64_t> transitionSequence);
    ::media::Status markReadyForActivation(
        std::uint64_t generation,
        std::uint64_t transitionSequence);
    ::media::Result<std::optional<MediaAvReacquisitionActivationReservation>>
    reserveActivation(
        std::uint64_t generation,
        std::uint64_t transitionSequence);
    void abort() noexcept;

private:
    friend class MediaAvReacquisitionActivationReservation;
    friend class MediaAvGenerationArbitrationReservation;
    friend struct MediaAvReacquisitionCoordinatorTestAccess;

    MediaAvReacquisitionCoordinator(
        MediaAvSyncGroupKey groupKey,
        std::shared_ptr<MediaAvEpochTransitionService> transition,
        std::shared_ptr<MediaMasterClock> clock,
        std::vector<MediaAvGenerationParticipantGroup> participants,
        std::vector<std::shared_ptr<MediaNodeWakeup>> domainWakeups,
           MediaAvSourceLifecyclePlan lifecycle,
           std::weak_ptr<const MediaAvSyncGroupRuntime> output);

    ::media::Status failTerminalLocked(::media::ErrorInfo error);
    // Requires activation arbitration followed by m_mutex.
    ::media::Result<bool> requestSatisfiedLocked(
        const MediaAvReacquisitionRequest& request) const;
    ::media::Status beginRequestLocked(MediaAvReacquisitionRequest request);
    ::media::Status validatePublishedRequest(
        const MediaAvReacquisitionRequest& request, const MediaAvEpochTransitionSnapshot& active) const;
    std::unique_lock<std::mutex> acquireActivationArbitration();
    bool matchesActiveRequest(
        const MediaAvReacquisitionRequest& request) const noexcept;
    bool matchesTransition(
        std::uint64_t generation,
        std::uint64_t transitionSequence) const noexcept;
    MediaAvStartupReleaseDisposition classifyReleaseLocked(
        MediaAvStartupReleaseKind kind,
        std::uint64_t generation,
        std::optional<std::uint64_t> transitionSequence) const noexcept;
    ::media::Status authorizePublication(
        MediaAvReacquisitionActivationReservation& reservation);
    ::media::Status finalizePublication(
        MediaAvReacquisitionActivationReservation& reservation);
    void releasePublished(
        MediaAvReacquisitionActivationReservation& reservation) noexcept;
    void abandon(
        MediaAvReacquisitionActivationReservation& reservation) noexcept;

    mutable std::mutex m_activationMutex;
    // Protected by activation arbitration. No lock survives a drain wait.
    std::optional<MediaAvScheduledDrain> m_scheduledDrain;
    std::mutex m_purgeMutex;
    mutable std::mutex m_mutex;
    mutable std::condition_variable m_activationWaitChanged;
    std::size_t m_activationWaiters = 0;
    MediaAvSyncGroupKey m_groupKey;
    MediaAvSourceLifecyclePlan m_lifecycle;
    std::weak_ptr<const MediaAvSyncGroupRuntime> m_output;
    std::optional<MediaAvReacquisitionRequest> m_queuedRequest;
    std::optional<MediaAvSourceClockEvidence> m_clockEvidence;
    std::shared_ptr<MediaAvEpochTransitionService> m_transitionService;
    std::shared_ptr<MediaMasterClock> m_clock;
    std::vector<MediaAvGenerationParticipantGroup> m_participants;
    std::vector<std::shared_ptr<MediaNodeWakeup>> m_domainWakeups;
    MediaAvReacquisitionPhase m_phase =
        MediaAvReacquisitionPhase::Inactive;
    std::optional<MediaAvReacquisitionRequest> m_request;
    std::optional<MediaAvGenerationPurge> m_transition;
    std::optional<std::uint64_t> m_inFlightTransitionSequence;
    std::optional<std::uint64_t> m_lastPublishedTransitionSequence;
    std::optional<MediaRunningTime> m_beganAt;
    std::optional<::media::ErrorInfo> m_firstError;
};

} // namespace media::ffmpeg::graph
