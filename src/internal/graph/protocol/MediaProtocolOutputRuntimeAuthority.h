#pragma once

#include "internal/graph/model/MediaTranscodeStreamSet.h"
#include "internal/graph/protocol/MediaProtocolOutputSessionKey.h"
#include "internal/graph/runtime/MediaNodeProcessResult.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "internal/graph/sync/MediaAvEpochTransitionService.h"
#include "internal/graph/time/MediaMasterClock.h"
#include "internal/graph/time/MediaClockDomainIdentity.h"
#include "internal/graph/time/MediaSharedNtpEpoch.h"
#include "media_transcode/Result.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <variant>

namespace media::ffmpeg::graph {

class MediaCanonicalAccessUnitBuffer;
struct MediaTsEncodedStartupPlan;

struct MediaEncodedOutputActivationCandidate final {
    MediaBufferRef event;
    MediaRunningTime firstEmit;
    MediaRunningTime transportLead;
};

struct MediaProtocolOutputActivation final {
    MediaRunningTime sourceStart;
    MediaRunningTime masterRelease;
    std::uint64_t generation;
    std::optional<std::uint64_t> completedTransitionSequence;
    std::optional<MediaRunningTime> encodedTransportLead = std::nullopt;

    ::media::Result<MediaPlaybackEpoch> playbackEpochFor(std::uint64_t mediaGeneration) const
    {
        if (mediaGeneration != generation)
            return ::media::Result<MediaPlaybackEpoch>::failure(::media::ErrorInfo::invalidArgument(
                "Media generation differs from the protocol output activation"));
        return ::media::Result<MediaPlaybackEpoch>::success({sourceStart, masterRelease, generation, MediaRunningTime::fromNanoseconds(0)});
    }

    friend bool operator==(const MediaProtocolOutputActivation&,
                           const MediaProtocolOutputActivation&) = default;
};

class MediaProtocolOutputCommitReservation final {
public:
    explicit MediaProtocolOutputCommitReservation(
        MediaAvOutputPermitCommitReservation reservation) noexcept;
    explicit MediaProtocolOutputCommitReservation(
        std::unique_lock<std::mutex> reservation) noexcept;

    MediaProtocolOutputCommitReservation(
        MediaProtocolOutputCommitReservation&&) noexcept = default;
    MediaProtocolOutputCommitReservation& operator=(
        MediaProtocolOutputCommitReservation&&) noexcept = default;
    MediaProtocolOutputCommitReservation(
        const MediaProtocolOutputCommitReservation&) = delete;
    MediaProtocolOutputCommitReservation& operator=(
        const MediaProtocolOutputCommitReservation&) = delete;

private:
    std::variant<MediaAvOutputPermitCommitReservation,
                 std::unique_lock<std::mutex>> m_reservation;
};

class MediaProtocolOutputRuntimeAuthority : public MediaMasterClock {
public:
    virtual ~MediaProtocolOutputRuntimeAuthority() = default;
    virtual const MediaProtocolOutputSessionKey& sessionKey() const noexcept = 0;
    virtual MediaTranscodeStreamSet streamSet() const noexcept = 0;
    virtual MediaClockDomainIdentity clockDomainIdentity() const noexcept = 0;
    virtual ::media::Result<MediaProtocolOutputActivation>
    validateActivation(const MediaBufferRef& buffer) const = 0;
    virtual ::media::Result<MediaProtocolOutputActivation>
    currentActivation() const = 0;
    virtual ::media::Result<MediaProtocolOutputCommitReservation>
    reserveCommit(std::uint64_t generation) const = 0;
    virtual ::media::Result<MediaRunningTime> now() const noexcept = 0;
    virtual const std::shared_ptr<const MediaSharedNtpEpoch>&
    sharedNtpEpoch() const noexcept = 0;
    virtual MediaNodeProcessResult::DeadlineWait deadlineWait(
        MediaRunningTime deadline,
        MediaNodeDeadlineWakePolicy wakePolicy) const = 0;
    virtual void markAborted() noexcept = 0;
};

class MediaChannel;
class MediaAvSyncGroupRuntime;

class MediaAvProtocolOutputRuntimeAuthority final
    : public MediaProtocolOutputRuntimeAuthority {
public:
    static ::media::Result<
        std::shared_ptr<MediaAvProtocolOutputRuntimeAuthority>> create(
        std::shared_ptr<MediaAvSyncGroupRuntime> group, std::shared_ptr<const MediaTsEncodedStartupPlan> tsStartup);

    ~MediaAvProtocolOutputRuntimeAuthority() override;
    bool hasAutomaticTsStartup() const noexcept;
    ::media::Status completeSubmittedSourceDrain(std::uint64_t generation);
    ::media::Result<MediaEncodedOutputActivationCandidate> prepareEncodedOutput(
        const MediaCanonicalAccessUnitBuffer& video, const MediaCanonicalAccessUnitBuffer& audio,
        MediaRunningTime activationLead, MediaRunningTime transportLead,
        const MediaChannel& videoQueue, const MediaChannel& audioQueue);
    ::media::Status bindEncodedOutput(
        const MediaEncodedOutputActivationCandidate& prepared, const MediaAvActivatedOutputPermitReservation& sample);
    const MediaProtocolOutputSessionKey& sessionKey() const noexcept override;
    MediaTranscodeStreamSet streamSet() const noexcept override;
    MediaClockDomainIdentity clockDomainIdentity() const noexcept override;
    ::media::Result<MediaProtocolOutputActivation>
    validateActivation(const MediaBufferRef& buffer) const override;
    ::media::Result<MediaProtocolOutputActivation>
    currentActivation() const override;
    ::media::Result<MediaProtocolOutputCommitReservation>
    reserveCommit(std::uint64_t generation) const override;
    ::media::Result<MediaRunningTime> now() const noexcept override;
    const std::shared_ptr<const MediaSharedNtpEpoch>&
    sharedNtpEpoch() const noexcept override;
    MediaNodeProcessResult::DeadlineWait deadlineWait(
        MediaRunningTime deadline,
        MediaNodeDeadlineWakePolicy wakePolicy) const override;
    void markAborted() noexcept override;

private:
    MediaAvProtocolOutputRuntimeAuthority(
        MediaProtocolOutputSessionKey sessionKey,
        std::shared_ptr<MediaAvSyncGroupRuntime> group, std::shared_ptr<const MediaTsEncodedStartupPlan> tsStartup) noexcept;

    MediaProtocolOutputSessionKey m_sessionKey;
    std::shared_ptr<MediaAvSyncGroupRuntime> m_group;
    const std::shared_ptr<const MediaTsEncodedStartupPlan> m_tsStartup;
    struct StartupObservation {
        std::uint64_t generation;
        MediaRunningTime sampled, origin, required, firstEmit, firstDispatch;
    };
    std::optional<StartupObservation> m_startupObservation;
    mutable std::mutex m_encodedActivationMutex;
    std::optional<MediaProtocolOutputActivation> m_encodedActivation;
};

class MediaVideoProtocolOutputRuntimeAuthority final
    : public MediaProtocolOutputRuntimeAuthority {
public:
    static ::media::Result<
        std::shared_ptr<MediaVideoProtocolOutputRuntimeAuthority>> create(
        MediaProtocolOutputSessionKey sessionKey,
        std::uint64_t initialGeneration);
    MediaRunningTime timeAt(std::chrono::steady_clock::time_point instant) const noexcept;
    ::media::Result<std::shared_ptr<MediaVideoProtocolOutputRuntimeAuthority>>
    fork(MediaProtocolOutputSessionKey sessionKey,
         std::uint64_t initialGeneration) const;

    ::media::Result<MediaBufferRef> activate(
        MediaRunningTime sourceStart,
        MediaRunningTime transportLead);
    const MediaProtocolOutputSessionKey& sessionKey() const noexcept override;
    MediaTranscodeStreamSet streamSet() const noexcept override;
    MediaClockDomainIdentity clockDomainIdentity() const noexcept override;
    ::media::Result<MediaProtocolOutputActivation>
    validateActivation(const MediaBufferRef& buffer) const override;
    ::media::Result<MediaProtocolOutputActivation>
    currentActivation() const override;
    ::media::Result<MediaProtocolOutputCommitReservation>
    reserveCommit(std::uint64_t generation) const override;
    ::media::Result<MediaRunningTime> now() const noexcept override;
    const std::shared_ptr<const MediaSharedNtpEpoch>&
    sharedNtpEpoch() const noexcept override;
    MediaNodeProcessResult::DeadlineWait deadlineWait(
        MediaRunningTime deadline,
        MediaNodeDeadlineWakePolicy wakePolicy) const override;
    void markAborted() noexcept override;

private:
    MediaVideoProtocolOutputRuntimeAuthority(
        MediaProtocolOutputSessionKey sessionKey,
        std::uint64_t initialGeneration,
        std::shared_ptr<const MediaSteadyClockDomain> steadyDomain,
        std::shared_ptr<const MediaSharedNtpEpoch> sharedNtpEpoch) noexcept;

    MediaProtocolOutputSessionKey m_sessionKey;
    std::uint64_t m_initialGeneration;
    std::shared_ptr<const MediaSteadyClockDomain> m_steadyDomain;
    std::shared_ptr<const MediaSharedNtpEpoch> m_sharedNtpEpoch;
    mutable std::mutex m_mutex;
    std::optional<MediaProtocolOutputActivation> m_activation;
    bool m_aborted = false;
};

} // namespace media::ffmpeg::graph
