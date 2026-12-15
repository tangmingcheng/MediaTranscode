#include "internal/graph/protocol/MediaProtocolOutputRuntimeAuthority.h"

#include "internal/graph/runtime/buffer/MediaPlaybackEpochActivatedBuffer.h"
#include "internal/graph/runtime/buffer/MediaVideoOutputActivatedBuffer.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"

#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"

#include "internal/graph/planner/realtime/MediaTsEncodedStartupPlan.h"
#include <algorithm>
#include "internal/graph/runtime/channel/MediaChannel.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include <sstream>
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
    std::shared_ptr<MediaAvSyncGroupRuntime> group, std::shared_ptr<const MediaTsEncodedStartupPlan> tsStartup) noexcept
    : m_sessionKey(std::move(sessionKey)), m_group(std::move(group)), m_tsStartup(std::move(tsStartup))
{
}

::media::Result<std::shared_ptr<MediaAvProtocolOutputRuntimeAuthority>>
MediaAvProtocolOutputRuntimeAuthority::create(
    std::shared_ptr<MediaAvSyncGroupRuntime> group, std::shared_ptr<const MediaTsEncodedStartupPlan> tsStartup)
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
                std::move(sessionKey), std::move(group), std::move(tsStartup))));
}

namespace {

class QueuedTsStartupPrefix final : public MediaTsStartupPrefix {
    struct Stream {
        const MediaCanonicalAccessUnitBuffer* head;
        const MediaChannel& queue;
        MediaChannel::Prefix prefix;
        std::size_t offset = 0;
        MediaBufferRef lease{};
    };
public:
    QueuedTsStartupPrefix(const MediaCanonicalAccessUnitBuffer& video, const MediaChannel& videoQueue,
        const MediaCanonicalAccessUnitBuffer& audio, const MediaChannel& audioQueue, bool lookAhead)
        : m_video{&video, videoQueue, lookAhead ? videoQueue.readablePrefix() : MediaChannel::Prefix{}},
          m_audio{&audio, audioQueue, lookAhead ? audioQueue.readablePrefix() : MediaChannel::Prefix{}} {}

    ::media::Result<const MediaCanonicalAccessUnitBuffer*> next() override
    {
        using Result = ::media::Result<const MediaCanonicalAccessUnitBuffer*>;
        if (m_previous) {
            auto& stream = *m_previous;
            stream.lease.reset();
            if (stream.prefix.size) {
                auto item = stream.queue.peek(stream.prefix, stream.offset++);
                if (!item) return Result::failure(item.error());
                stream.lease = std::move(item).value();
            }
            stream.head = dynamic_cast<const MediaCanonicalAccessUnitBuffer*>(stream.lease.get());
            if (stream.lease && !stream.head && !dynamic_cast<const MediaControlBuffer*>(stream.lease.get()))
                return Result::failure(::media::ErrorInfo::invalidArgument("Unexpected buffer in encoded startup queue"));
            if (stream.head && stream.head->stream() != (&stream == &m_video ? MediaScheduledStream::Video : MediaScheduledStream::Audio))
                return Result::failure(::media::ErrorInfo::invalidArgument("Encoded startup queue stream mismatch"));
        }
        if (!m_video.head && !m_audio.head) return Result::success(nullptr);
        m_previous = m_video.head ? &m_video : &m_audio;
        if (m_video.head && m_audio.head) {
            auto video = m_video.head->canonicalDispatch();
            auto audio = m_audio.head->canonicalDispatch();
            if (!video || !audio) return Result::failure(!video ? video.error() : audio.error());
            if (audio.value() < video.value()) m_previous = &m_audio;
        }
        return Result::success(m_previous->head);
    }
private:
    Stream m_video, m_audio;
    Stream* m_previous = nullptr;
};

} // namespace

bool MediaAvProtocolOutputRuntimeAuthority::hasAutomaticTsStartup() const noexcept
{
    return m_tsStartup && m_tsStartup->preparedTransportLead < m_tsStartup->encodedReservationLead;
}

::media::Result<MediaEncodedOutputActivationCandidate>
MediaAvProtocolOutputRuntimeAuthority::prepareEncodedOutput(
    const MediaCanonicalAccessUnitBuffer& video, const MediaCanonicalAccessUnitBuffer& audio,
    MediaRunningTime activationLead, MediaRunningTime transportLead,
    const MediaChannel& videoQueue, const MediaChannel& audioQueue)
{
    using Result = ::media::Result<MediaEncodedOutputActivationCandidate>;
    if (m_group->plan().domainRole != MediaAvSyncDomainRole::ContinuousOutput ||
        activationLead.nanoseconds() <= 0 || transportLead.nanoseconds() <= 0)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Encoded A/V activation requires a continuous output domain and positive planned leads"));
    if (video.stream() != MediaScheduledStream::Video || audio.stream() != MediaScheduledStream::Audio ||
        video.generation() != audio.generation())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Continuous output requires both initial encoded heads in one generation"));
    const auto generation = video.generation();
    auto videoDispatch = video.canonicalDispatch();
    if (!videoDispatch) return Result::failure(videoDispatch.error());
    auto audioDispatch = audio.canonicalDispatch();
    if (!audioDispatch) return Result::failure(audioDispatch.error());
    if (m_tsStartup) {
        if (m_tsStartup->mux.transportDecodeLead() != transportLead)
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "TS startup and scheduler disagree on the admitted transport lead"));
        QueuedTsStartupPrefix prefix(video, videoQueue, audio, audioQueue, hasAutomaticTsStartup());
        auto selected = m_tsStartup->selectTransportLead(prefix);
        if (!selected) return Result::failure(selected.error());
        auto preparation = activationLead.checkedSubtract(transportLead);
        if (!preparation || preparation.value().nanoseconds() <= 0)
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "TS activation lacks a positive protocol preparation interval"));
        transportLead = selected.value();
        auto activeLead = transportLead.checkedAdd(preparation.value());
        if (!activeLead) return Result::failure(activeLead.error());
        activationLead = activeLead.value();
    }
    const auto firstDispatch = (std::min)(videoDispatch.value(), audioDispatch.value());
    auto sample = m_group->reserveActivatedOutput();
    if (!sample) return Result::failure(sample.error());
    const auto& origin = sample.value().activation;
    if (origin.epoch().generation != generation)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Encoded A/V activation generation differs from its sample epoch"));
    std::lock_guard lock(m_encodedActivationMutex);
    if (m_encodedActivation)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Continuous A/V output already has a network activation"));
    auto current = now();
    if (!current) return Result::failure(current.error());
    auto earliestDispatch = current.value().checkedAdd(activationLead);
    if (!earliestDispatch) return Result::failure(earliestDispatch.error());
    auto offset = firstDispatch.checkedSubtract(origin.epoch().sourceStart);
    if (!offset) return Result::failure(offset.error());
    auto release = earliestDispatch.value().checkedSubtract(offset.value());
    if (!release) return Result::failure(release.error());
    const auto network = origin.reanchor((std::max)(release.value(), origin.epoch().masterRelease));
    auto dispatch = network.epoch().mapCanonicalToMaster(firstDispatch);
    if (!dispatch) return Result::failure(dispatch.error());
    auto emit = dispatch.value().checkedSubtract(transportLead);
    if (!emit) return Result::failure(emit.error());
    auto event = MediaPlaybackEpochActivatedBuffer::create(
        m_group->key(), network, sample.value().completedTransitionSequence);
    if (!event) return Result::failure(event.error());
    if (m_tsStartup && mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State))
        m_startupObservation.emplace(StartupObservation{generation, current.value(),
            origin.epoch().masterRelease, release.value(), emit.value(), dispatch.value()});
    return Result::success({std::move(event).value(), emit.value(), transportLead});
}

MediaAvProtocolOutputRuntimeAuthority::~MediaAvProtocolOutputRuntimeAuthority()
{
    if (!m_startupObservation) return;
    const auto& epoch = *m_startupObservation;
    try {
        std::ostringstream out;
        out << "ts_startup_epoch generation=" << epoch.generation
            << " sampled_master_ns=" << epoch.sampled.nanoseconds()
            << " origin_release_ns=" << epoch.origin.nanoseconds()
            << " required_release_ns=" << epoch.required.nanoseconds()
            << " first_emit_ns=" << epoch.firstEmit.nanoseconds()
            << " first_dispatch_ns=" << epoch.firstDispatch.nanoseconds();
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode, out.str());
    } catch (...) {
        // Keep teardown independent of the diagnostic sink.
    }
}

::media::Status MediaAvProtocolOutputRuntimeAuthority::bindEncodedOutput(
    const MediaEncodedOutputActivationCandidate& prepared, const MediaAvActivatedOutputPermitReservation& sample)
{
    const auto* event = dynamic_cast<const MediaPlaybackEpochActivatedBuffer*>(prepared.event.get());
    if (!event || prepared.transportLead.nanoseconds() <= 0 || event->groupKey() != m_group->key() ||
        event->completedTransitionSequence() != sample.completedTransitionSequence ||
        event->activation() != sample.activation.reanchor(event->epoch().masterRelease))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Prepared continuous network activation differs from its reserved sample epoch"));
    std::lock_guard lock(m_encodedActivationMutex);
    if (m_encodedActivation) return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
        "Continuous network activation is already bound"));
    m_encodedActivation = MediaProtocolOutputActivation{event->epoch().sourceStart,
        event->epoch().masterRelease, event->epoch().generation, event->completedTransitionSequence(), prepared.transportLead};
    return ::media::Status::success();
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

::media::Status MediaAvProtocolOutputRuntimeAuthority::completeSubmittedSourceDrain(std::uint64_t generation)
{
    const auto& plan = m_group->plan();
    if (plan.domainRole != MediaAvSyncDomainRole::SharedSourceOutput || !plan.projectMpegTsOutput)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "A sender drain acknowledgement requires a shared A/V MPEG-TS output"));
    return m_group->requestReacquisition({generation, MediaAvReacquisitionReason::SourceDrained});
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
    if (m_group->plan().domainRole == MediaAvSyncDomainRole::ContinuousOutput) {
        std::lock_guard lock(m_encodedActivationMutex);
        if (!m_encodedActivation) return ::media::Result<MediaProtocolOutputActivation>::failure(
            ::media::ErrorInfo::notInitialized("Continuous A/V network output has no encoded activation"));
        return ::media::Result<MediaProtocolOutputActivation>::success(*m_encodedActivation);
    }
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
    if (m_group->plan().domainRole == MediaAvSyncDomainRole::ContinuousOutput) {
        std::lock_guard lock(m_encodedActivationMutex);
        if (!m_encodedActivation || m_encodedActivation->generation != generation)
            return ::media::Result<MediaProtocolOutputCommitReservation>::failure(
                ::media::ErrorInfo::notInitialized("Network output requires its encoded activation"));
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
    return ::media::Result<MediaRunningTime>::success(timeAt(std::chrono::steady_clock::now()));
}

MediaRunningTime MediaVideoProtocolOutputRuntimeAuthority::timeAt(
    std::chrono::steady_clock::time_point instant) const noexcept
{
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
        instant - m_steadyDomain->anchor);
    return MediaRunningTime::fromNanoseconds(elapsed.count());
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
