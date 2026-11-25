#include "internal/graph/protocol/MediaProtocolOutputRuntimeAuthority.h"

#include "internal/graph/runtime/buffer/MediaPlaybackEpochActivatedBuffer.h"
#include "internal/graph/runtime/buffer/MediaVideoOutputActivatedBuffer.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"

#include <chrono>
#include <utility>

namespace media::ffmpeg::graph {

MediaProtocolOutputCommitReservation::MediaProtocolOutputCommitReservation(
    MediaAvOutputPermitCommitReservation reservation) noexcept
    : m_reservation(std::in_place_type<MediaAvOutputPermitCommitReservation>,
                    std::move(reservation))
{
}

MediaProtocolOutputCommitReservation::MediaProtocolOutputCommitReservation(
    std::unique_lock<std::mutex> reservation) noexcept
    : m_reservation(std::in_place_type<std::unique_lock<std::mutex>>,
                    std::move(reservation))
{
}

MediaAvProtocolOutputRuntimeAuthority::
MediaAvProtocolOutputRuntimeAuthority(
    MediaProtocolOutputSessionKey sessionKey,
    std::shared_ptr<MediaAvSyncGroupRuntime> group) noexcept
    : m_sessionKey(std::move(sessionKey)), m_group(std::move(group))
{
}

::media::Result<std::shared_ptr<MediaAvProtocolOutputRuntimeAuthority>>
MediaAvProtocolOutputRuntimeAuthority::create(
    std::shared_ptr<MediaAvSyncGroupRuntime> group)
{
    if (!group || !group->key().valid() || !group->clock()) {
        return ::media::Result<
            std::shared_ptr<MediaAvProtocolOutputRuntimeAuthority>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V protocol output authority requires one registered sync group"));
    }
    MediaProtocolOutputSessionKey sessionKey(group->key().value());
    return ::media::Result<
        std::shared_ptr<MediaAvProtocolOutputRuntimeAuthority>>::success(
        std::shared_ptr<MediaAvProtocolOutputRuntimeAuthority>(
            new MediaAvProtocolOutputRuntimeAuthority(
                std::move(sessionKey), std::move(group))));
}

const MediaProtocolOutputSessionKey&
MediaAvProtocolOutputRuntimeAuthority::sessionKey() const noexcept
{
    return m_sessionKey;
}

MediaClockDomainIdentity MediaAvProtocolOutputRuntimeAuthority::clockDomainIdentity() const noexcept
{
    return MediaClockDomainIdentity(std::shared_ptr<const MediaMasterClock>(m_group->clock()));
}

MediaTranscodeStreamSet
MediaAvProtocolOutputRuntimeAuthority::streamSet() const noexcept
{
    return MediaTranscodeStreamSet::AudioVideo;
}

::media::Result<MediaProtocolOutputActivation>
MediaAvProtocolOutputRuntimeAuthority::validateActivation(
    const MediaBufferRef& buffer) const
{
    const auto* activated =
        dynamic_cast<const MediaPlaybackEpochActivatedBuffer*>(buffer.get());
    if (!activated) {
        return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V protocol output authority requires an activated playback epoch"));
    }
    if (activated->groupKey() != m_group->key()) {
        return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V protocol output authority rejects an activation from another group"));
    }
    if (m_group->lifecycleState() !=
        MediaAvSyncGroupRuntime::LifecycleState::Active) {
        return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V protocol output authority requires an active sync group"));
    }
    auto current = currentActivation();
    if (!current) return current;
    const auto& epoch = activated->epoch();
    const auto& authoritative = current.value();
    if (epoch.sourceStart != authoritative.sourceStart ||
        epoch.masterRelease != authoritative.masterRelease ||
        epoch.generation != authoritative.generation) {
        return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V protocol output activation differs from its group epoch"));
    }
    if (activated->completedTransitionSequence() != authoritative.completedTransitionSequence) {
        return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V protocol output activation differs from its completed transition"));
    }
    return current;
}

::media::Result<MediaProtocolOutputActivation>
MediaAvProtocolOutputRuntimeAuthority::currentActivation() const
{
    const auto transition = m_group->epochTransitionSnapshot();
    const auto* epoch = transition.playbackEpoch();
    if (!epoch) {
        return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::notInitialized("A/V sync group has no active playback epoch"));
    }
    return ::media::Result<MediaProtocolOutputActivation>::success(
        MediaProtocolOutputActivation{
            epoch->sourceStart,
            epoch->masterRelease,
            epoch->generation,
            transition.completedTransitionSequence});
}

::media::Result<MediaProtocolOutputCommitReservation>
MediaAvProtocolOutputRuntimeAuthority::reserveCommit(
    std::uint64_t generation) const
{
    auto permit = m_group->reserveOutputCommit(generation);
    if (!permit) {
        return ::media::Result<MediaProtocolOutputCommitReservation>::failure(
            permit.error());
    }
    return ::media::Result<MediaProtocolOutputCommitReservation>::success(
        MediaProtocolOutputCommitReservation(std::move(permit).value()));
}

::media::Result<MediaRunningTime>
MediaAvProtocolOutputRuntimeAuthority::now() const noexcept
{
    return m_group->clock()->now();
}

const std::shared_ptr<const MediaSharedNtpEpoch>&
MediaAvProtocolOutputRuntimeAuthority::sharedNtpEpoch() const noexcept
{
    return m_group->sharedNtpEpoch();
}

MediaNodeProcessResult::DeadlineWait
MediaAvProtocolOutputRuntimeAuthority::deadlineWait(
    MediaRunningTime deadline,
    MediaNodeDeadlineWakePolicy wakePolicy) const
{
    return MediaNodeProcessResult::DeadlineWait(
        m_group->key(), deadline, wakePolicy);
}

void MediaAvProtocolOutputRuntimeAuthority::markAborted() noexcept
{
    m_group->markAborted();
}

MediaVideoProtocolOutputRuntimeAuthority::
MediaVideoProtocolOutputRuntimeAuthority(
    MediaProtocolOutputSessionKey sessionKey,
    std::uint64_t initialGeneration,
    std::shared_ptr<const MediaSteadyClockDomain> steadyDomain,
    std::shared_ptr<const MediaSharedNtpEpoch> sharedNtpEpoch) noexcept
    : m_sessionKey(std::move(sessionKey)),
      m_initialGeneration(initialGeneration),
      m_steadyDomain(std::move(steadyDomain)),
      m_sharedNtpEpoch(std::move(sharedNtpEpoch))
{
}

::media::Result<std::shared_ptr<MediaVideoProtocolOutputRuntimeAuthority>>
MediaVideoProtocolOutputRuntimeAuthority::fork(
    MediaProtocolOutputSessionKey sessionKey,
    std::uint64_t initialGeneration) const
{
    using Result = ::media::Result<
        std::shared_ptr<MediaVideoProtocolOutputRuntimeAuthority>>;
    if (!sessionKey.valid() || initialGeneration == 0) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Output branch clock requires a session key and generation"));
    }
    return Result::success(std::shared_ptr<MediaVideoProtocolOutputRuntimeAuthority>(
        new MediaVideoProtocolOutputRuntimeAuthority(
            std::move(sessionKey), initialGeneration, m_steadyDomain,
            m_sharedNtpEpoch)));
}

::media::Result<std::shared_ptr<MediaVideoProtocolOutputRuntimeAuthority>>
MediaVideoProtocolOutputRuntimeAuthority::create(
    MediaProtocolOutputSessionKey sessionKey,
    std::uint64_t initialGeneration)
{
    if (!sessionKey.valid() || initialGeneration == 0) {
        return ::media::Result<std::shared_ptr<
            MediaVideoProtocolOutputRuntimeAuthority>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly protocol output authority requires a session key and initial generation"));
    }
    const auto steadyAnchor = std::chrono::steady_clock::now();
    const auto wallAnchor =
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::system_clock::now().time_since_epoch());
    auto ntp = MediaSharedNtpEpoch::create(
        MediaRunningTime::fromNanoseconds(0), wallAnchor);
    if (!ntp) {
        return ::media::Result<std::shared_ptr<
            MediaVideoProtocolOutputRuntimeAuthority>>::failure(ntp.error());
    }
    return ::media::Result<std::shared_ptr<
        MediaVideoProtocolOutputRuntimeAuthority>>::success(
        std::shared_ptr<MediaVideoProtocolOutputRuntimeAuthority>(
            new MediaVideoProtocolOutputRuntimeAuthority(
                std::move(sessionKey), initialGeneration,
                std::make_shared<const MediaSteadyClockDomain>(steadyAnchor),
                std::make_shared<const MediaSharedNtpEpoch>(
                    std::move(ntp).value()))));
}

::media::Result<MediaBufferRef>
MediaVideoProtocolOutputRuntimeAuthority::activate(
    MediaRunningTime sourceStart,
    MediaRunningTime transportLead)
{
    auto current = now();
    if (!current) return ::media::Result<MediaBufferRef>::failure(current.error());
    auto release = current.value().checkedAdd(transportLead);
    if (!release) {
        return ::media::Result<MediaBufferRef>::failure(release.error());
    }
    MediaProtocolOutputActivation activation{
        sourceStart, release.value(), m_initialGeneration, std::nullopt};
    auto buffer = MediaVideoOutputActivatedBuffer::create(
        m_sessionKey, activation);
    if (!buffer) return buffer;
    std::lock_guard lock(m_mutex);
    if (m_aborted || m_activation) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly protocol output authority rejects duplicate activation"));
    }
    m_activation = activation;
    return buffer;
}

const MediaProtocolOutputSessionKey&
MediaVideoProtocolOutputRuntimeAuthority::sessionKey() const noexcept
{
    return m_sessionKey;
}

MediaClockDomainIdentity MediaVideoProtocolOutputRuntimeAuthority::clockDomainIdentity() const noexcept
{
    return MediaClockDomainIdentity(m_steadyDomain);
}

MediaTranscodeStreamSet
MediaVideoProtocolOutputRuntimeAuthority::streamSet() const noexcept
{
    return MediaTranscodeStreamSet::VideoOnly;
}

::media::Result<MediaProtocolOutputActivation>
MediaVideoProtocolOutputRuntimeAuthority::validateActivation(
    const MediaBufferRef& buffer) const
{
    const auto* activated =
        dynamic_cast<const MediaVideoOutputActivatedBuffer*>(buffer.get());
    std::lock_guard lock(m_mutex);
    if (!activated || activated->sessionKey() != m_sessionKey ||
        m_aborted || !m_activation ||
        activated->activation() != *m_activation) {
        return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly protocol output authority rejects mismatched activation"));
    }
    return ::media::Result<MediaProtocolOutputActivation>::success(
        *m_activation);
}

::media::Result<MediaProtocolOutputActivation>
MediaVideoProtocolOutputRuntimeAuthority::currentActivation() const
{
    std::lock_guard lock(m_mutex);
    if (m_aborted || !m_activation) {
        return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly protocol output authority is not active"));
    }
    return ::media::Result<MediaProtocolOutputActivation>::success(
        *m_activation);
}

::media::Result<MediaProtocolOutputCommitReservation>
MediaVideoProtocolOutputRuntimeAuthority::reserveCommit(
    std::uint64_t generation) const
{
    std::unique_lock lock(m_mutex);
    if (m_aborted || !m_activation || generation != m_activation->generation) {
        return ::media::Result<MediaProtocolOutputCommitReservation>::failure(
            ::media::ErrorInfo::cancelled(
                "VideoOnly protocol output commit requires its active fixed generation"));
    }
    return ::media::Result<MediaProtocolOutputCommitReservation>::success(
        MediaProtocolOutputCommitReservation(std::move(lock)));
}

::media::Result<MediaRunningTime>
MediaVideoProtocolOutputRuntimeAuthority::now() const noexcept
{
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now() - m_steadyDomain->anchor);
    return ::media::Result<MediaRunningTime>::success(
        MediaRunningTime::fromNanoseconds(elapsed.count()));
}

const std::shared_ptr<const MediaSharedNtpEpoch>&
MediaVideoProtocolOutputRuntimeAuthority::sharedNtpEpoch() const noexcept
{
    return m_sharedNtpEpoch;
}

MediaNodeProcessResult::DeadlineWait
MediaVideoProtocolOutputRuntimeAuthority::deadlineWait(
    MediaRunningTime deadline,
    MediaNodeDeadlineWakePolicy wakePolicy) const
{
    return MediaNodeProcessResult::DeadlineWait(
        m_steadyDomain->anchor +
        std::chrono::nanoseconds(deadline.nanoseconds()),
        wakePolicy);
}

void MediaVideoProtocolOutputRuntimeAuthority::markAborted() noexcept
{
    std::lock_guard lock(m_mutex);
    m_aborted = true;
}

} // namespace media::ffmpeg::graph
