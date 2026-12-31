#pragma once

#include "internal/graph/planner/avsync/MediaAvSyncPlan.h"
#include "internal/graph/sync/MediaAvEpochTransitionService.h"
#include "internal/graph/sync/MediaAvReacquisitionCoordinator.h"
#include "internal/graph/sync/MediaAvReacquisitionRequest.h"
#include "internal/graph/sync/MediaAvSyncGroupKey.h"
#include "internal/graph/sync/MediaRtpIngressFrontiers.h"
#include "internal/graph/sync/MediaPlaybackEpoch.h"
#include "internal/graph/time/MediaMasterClock.h"
#include "internal/graph/time/MediaSharedNtpEpoch.h"
#include "internal/graph/time/MediaSteadyMasterClock.h"

#include <memory>
#include <mutex>
#include <optional>

namespace media::ffmpeg::graph {

class MediaNodeWakeup;
struct MediaCanonicalLineage;
struct MediaOutputAccessUnitIdentity;
class MediaSourceAccessUnitSequence;
struct MediaRtpSenderDeparture;
struct MediaRtpClockGroupSnapshot;
struct MediaAvReacquisitionCoordinatorTestAccess;

class MediaAvSyncGroupRuntime final {
public:
    enum class LifecycleState { AwaitingEpoch, Active, ReacquisitionRequired, Aborted };
    static ::media::Result<std::shared_ptr<MediaAvSyncGroupRuntime>> create(
        MediaAvSyncGroupKey key,
        MediaAvSyncPlan plan,
        std::shared_ptr<MediaMasterClock> clock,
        std::shared_ptr<const MediaSharedNtpEpoch> sharedNtpEpoch,
        std::shared_ptr<MediaAvEpochTransitionService> transitionService);

    const MediaAvSyncGroupKey& key() const noexcept { return m_key; }
    const MediaAvSyncPlan& plan() const noexcept { return m_plan; }
    const std::shared_ptr<MediaMasterClock>& clock() const noexcept { return m_clock; }
    const std::shared_ptr<const MediaSharedNtpEpoch>& sharedNtpEpoch() const noexcept
    {
        return m_sharedNtpEpoch;
    }
    MediaRtpIngressFrontiers* rtpIngressFrontiers() noexcept
    {
        return m_rtpIngressFrontiers ? &*m_rtpIngressFrontiers : nullptr;
    }
    ::media::Result<MediaPlaybackEpoch> playbackEpoch() const;
    MediaAvEpochTransitionSnapshot epochTransitionSnapshot() const noexcept;
    ::media::Status bindSharedRtpIngress(MediaStreamKind kind, std::int64_t reorderNs,
        const std::shared_ptr<MediaRtpDrainWakeup>& wakeup);
    ::media::Status observeSharedRtpClock(const MediaRtpClockGroupSnapshot& snapshot);
    ::media::Status bindVideoGapScheduler(const std::shared_ptr<MediaNodeWakeup>& wakeup);
    void observeRtpVideoLoss(std::uint64_t ingressGeneration, std::uint64_t firstAfterLoss) noexcept;
    ::media::Result<bool> admitVideoGridPoint(const MediaCanonicalLineage& point,
        MediaSourceAccessUnitSequence sourceSequence);
    ::media::Result<bool> sealVideoGridThrough(std::uint64_t generation,
        const MediaOutputAccessUnitIdentity& committed, MediaRunningTime audioDispatch);
    std::optional<MediaRunningTime> sealedVideoThrough(std::uint64_t generation) noexcept;
    std::uint64_t skippedVideoGridPoints() noexcept;
    ::media::Result<bool> beginSharedRtpDeparture(MediaStreamKind kind, const MediaRtpSenderDeparture& departure);
    ::media::Status beginSourceDrain(MediaAvSourceDrainRequest request);
    ::media::Status sealSourceDrainInput(std::uint64_t generation, MediaStreamKind stream,
        std::uint64_t ingressGeneration, std::uint64_t acceptedFrontier);
    ::media::Result<bool> acknowledgeSourceDrained(std::uint64_t generation, MediaStreamKind stream);
    std::optional<MediaAvSourceDrainSnapshot> sourceDrainSnapshot() const noexcept;
    ::media::Status completeSourceDrain(std::uint64_t generation);
    bool preservesActivatedOutput() const noexcept;
    ::media::Status observeClockEvidence(std::uint64_t generation, std::uint64_t revision);
    std::optional<MediaAvSourceClockEvidence> clockEvidence() const noexcept;
    ::media::Result<MediaAvOutputPermitCommitReservation>
    reserveOutputCommit(std::uint64_t generation) const;
    ::media::Result<MediaAvActivatedOutputPermitReservation>
    reserveActivatedOutput() const;
    ::media::Status pollEpochReacquisitionTimeout();
    ::media::Result<std::optional<MediaRunningTime>> progressGenerationPurge();
    ::media::Status requestReacquisition(MediaAvReacquisitionRequest request) noexcept;
    ::media::Status installReacquisitionCoordinator(
        std::shared_ptr<MediaAvReacquisitionCoordinator> coordinator);
    MediaAvReacquisitionSnapshot reacquisitionSnapshot() const noexcept;
    ::media::Result<MediaAvGenerationArbitrationReservation>
    reserveGenerationArbitration() const;
    ::media::Status markReacquisitionReadyForActivation(
        std::uint64_t generation,
        std::uint64_t transitionSequence);
    ::media::Result<std::optional<MediaAvReacquisitionActivationReservation>>
    reserveReacquisitionActivation(
        std::uint64_t generation,
        std::uint64_t transitionSequence);
    ::media::Result<MediaAvStartupReleaseDisposition> classifyStartupRelease(
        MediaAvStartupReleaseKind kind,
        std::uint64_t generation,
        std::optional<std::uint64_t> transitionSequence) const noexcept;
    ::media::Result<MediaAvStartupReleasePublicationReservation>
    reserveStartupReleasePublication(
        MediaAvStartupReleaseKind kind,
        std::uint64_t generation,
        std::optional<std::uint64_t> transitionSequence);
    void markAborted() noexcept;
    void shutdown() noexcept;
    LifecycleState lifecycleState() const noexcept;
    ::media::Result<MediaRunningTime> mapCanonicalToMaster(
        MediaRunningTime canonicalTime) const noexcept;

private:
    friend struct MediaAvReacquisitionCoordinatorTestAccess;

    MediaAvSyncGroupRuntime(MediaAvSyncGroupKey key,
                            MediaAvSyncPlan plan,
                            std::shared_ptr<MediaMasterClock> clock,
                            std::shared_ptr<const MediaSharedNtpEpoch> sharedNtpEpoch,
                            std::shared_ptr<MediaAvEpochTransitionService> transitionService);
    MediaAvReacquisitionCoordinator* reacquisitionCoordinator() const noexcept;
    MediaAvSyncGroupKey m_key;
    MediaAvSyncPlan m_plan;
    std::shared_ptr<MediaMasterClock> m_clock;
    std::shared_ptr<const MediaSharedNtpEpoch> m_sharedNtpEpoch;
    std::shared_ptr<MediaAvEpochTransitionService> m_transitionService;
    std::optional<MediaRtpIngressFrontiers> m_rtpIngressFrontiers;
    struct RtpMemberIdentity {
        std::uint64_t generation;
        std::uint32_t ssrc;
        bool operator==(const RtpMemberIdentity&) const = default;
    };
    struct SharedRtpClock {
        std::uint64_t generation;
        RtpMemberIdentity video;
        RtpMemberIdentity audio;
    };
    std::mutex m_sharedRtpMutex;
    struct SharedRtpIngress {
        std::int64_t reorderNs;
        std::weak_ptr<MediaRtpDrainWakeup> wakeup;
    };
    std::optional<SharedRtpIngress> m_videoIngress, m_audioIngress;
    std::optional<SharedRtpClock> m_sharedRtpClock;
    bool m_sharedRtpClockLocked = false;
    // Source owner, display grid producer and output scheduler arbitrate only
    // scalar facts under m_sharedRtpMutex, never frames or channel transfers.
    struct VideoLoss {
        std::uint64_t ingressGeneration;
        std::uint64_t firstAfterLoss;
        std::optional<std::uint64_t> playbackGeneration;
    };
    struct VideoGrid {
        std::uint64_t generation;
        std::uint64_t lastIssued;
        std::optional<MediaRunningTime> sealedThrough;
    };
    std::optional<VideoLoss> m_videoLoss;
    std::optional<VideoGrid> m_videoGrid;
    std::weak_ptr<MediaNodeWakeup> m_videoGapScheduler;
    std::uint64_t m_skippedGridPoints = 0;
    mutable std::mutex m_epochMutex;
    std::shared_ptr<MediaAvReacquisitionCoordinator>
        m_reacquisitionCoordinator;
};

} // namespace media::ffmpeg::graph
