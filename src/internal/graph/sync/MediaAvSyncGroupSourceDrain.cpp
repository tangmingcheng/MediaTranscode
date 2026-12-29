#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"

#include "internal/graph/runtime/threading/MediaNodeWakeup.h"
#include "internal/graph/protocol/rtp/MediaRtpClockGroupValidator.h"
#include "internal/graph/protocol/rtp/MediaRtpSourceUnavailable.h"

namespace media::ffmpeg::graph {
::media::Status MediaAvSyncGroupRuntime::bindSharedRtpIngress(MediaStreamKind kind, std::int64_t reorderNs,
    const std::shared_ptr<MediaRtpDrainWakeup>& wakeup)
{
    if ((kind != MediaStreamKind::Video && kind != MediaStreamKind::Audio) || reorderNs <= 0 || !wakeup)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Invalid shared RTP member ingress"));
    std::lock_guard lock(m_sharedRtpMutex);
    auto& ingress = kind == MediaStreamKind::Video ? m_videoIngress : m_audioIngress;
    if (ingress && (ingress->reorderNs != reorderNs || ingress->wakeup.lock() != wakeup))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Shared RTP member ingress changed"));
    ingress = SharedRtpIngress{reorderNs, wakeup};
    return ::media::Status::success();
}

::media::Status MediaAvSyncGroupRuntime::observeSharedRtpClock(const MediaRtpClockGroupSnapshot& snapshot)
{
    if (auto status = snapshot.validateMembers(MediaTranscodeStreamSet::AudioVideo); !status) return status;
    std::unique_lock lock(m_sharedRtpMutex);
    if (snapshot.state != MediaRtpClockGroupState::Locked) {
        m_sharedRtpClockLocked = false;
        return ::media::Status::success();
    }
    const auto& pair = *snapshot.locked;
    const SharedRtpClock observed{snapshot.groupGeneration,
        {pair.video.generation, pair.video.ssrc}, {pair.audio->generation, pair.audio->ssrc}};
    if (m_sharedRtpClock && (observed.generation < m_sharedRtpClock->generation ||
        (observed.generation == m_sharedRtpClock->generation &&
            (observed.video != m_sharedRtpClock->video || observed.audio != m_sharedRtpClock->audio))))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Shared RTP clock changed an established member or regressed its generation"));
    // A loss can be observed before the first pair of sender reports.
    // Associate it once, and never transfer it across a clock generation.
    if (m_videoLoss && observed.video.generation >= m_videoLoss->ingressGeneration) {
        if (observed.video.generation != m_videoLoss->ingressGeneration ||
            (m_videoLoss->playbackGeneration && *m_videoLoss->playbackGeneration != observed.generation))
            m_videoLoss.reset();
        else
            m_videoLoss->playbackGeneration = observed.generation;
    }
    const bool acquired = !m_sharedRtpClockLocked || !m_sharedRtpClock ||
        m_sharedRtpClock->generation != observed.generation;
    m_sharedRtpClock = observed;
    m_sharedRtpClockLocked = true;
    if (acquired && m_videoLoss) {
        auto wakeup = m_videoGapScheduler.lock();
        lock.unlock();
        if (wakeup) wakeup->notify();
    }
    return ::media::Status::success();
}

::media::Result<bool> MediaAvSyncGroupRuntime::beginSharedRtpDeparture(
    MediaStreamKind kind, const MediaRtpSenderDeparture& departure)
{
    using Result = ::media::Result<bool>;
    auto arbitration = reserveGenerationArbitration();
    if (!arbitration) return Result::failure(arbitration.error());
    const auto& active = arbitration.value().epoch();
    const auto* epoch = active.playbackEpoch();
    if (active.poisoned) return Result::failure(::media::ErrorInfo::cancelled("RTP departure after group failure"));
    if (!active.outputPermitted || !epoch) return Result::success(false);
    std::unique_lock lock(m_sharedRtpMutex);
    if (!m_sharedRtpClockLocked || !m_sharedRtpClock || m_sharedRtpClock->generation != epoch->generation ||
        !m_videoIngress || !m_audioIngress ||
        (kind != MediaStreamKind::Video && kind != MediaStreamKind::Audio))
        return Result::failure(::media::ErrorInfo::invalidArgument("RTP departure lacks its active clock and reorder bounds"));
    const auto& clock = *m_sharedRtpClock;
    const auto& sender = kind == MediaStreamKind::Video ? clock.video : clock.audio;
    if (departure.ingressGeneration != sender.generation || departure.ssrc != sender.ssrc)
        return Result::failure(::media::ErrorInfo::invalidArgument("RTP departure differs from its active member"));
    const auto member = [&](MediaStreamKind stream, RtpMemberIdentity identity, std::int64_t delay) {
        return makeMediaAvSourceDrainMember(identity.generation, identity.ssrc,
            stream == kind ? MediaAvSourceCloseReason::SenderLeft : MediaAvSourceCloseReason::GroupClose,
            departure.observedAtNs, delay);
    };
    auto video = member(MediaStreamKind::Video, clock.video, m_videoIngress->reorderNs);
    auto audio = member(MediaStreamKind::Audio, clock.audio, m_audioIngress->reorderNs);
    if (!video || !audio) return Result::failure(video ? audio.error() : video.error());
    // Preserve the validated member in the tracker, but never start another
    // closing obligation once the ordered output stop has won arbitration.
    if (arbitration.value().scheduledDrain()) return Result::success(true);
    auto peer = (kind == MediaStreamKind::Video ? m_audioIngress : m_videoIngress)->wakeup.lock();
    if (!peer) return Result::failure(::media::ErrorInfo::notInitialized("Shared RTP drain lost its peer ingress"));
    auto begun = beginSourceDrain({epoch->generation, video.value(), audio.value()});
    if (!begun) return Result::failure(begun.error());
    lock.unlock();
    peer->notifyRtpDrain();
    return Result::success(true);
}

::media::Status MediaAvSyncGroupRuntime::beginSourceDrain(MediaAvSourceDrainRequest request)
{
    const bool contribution = m_plan.domainRole == MediaAvSyncDomainRole::SourceContribution &&
        m_plan.sourceLifecycle && m_plan.sourceLifecycle->mode == MediaAvSourceLifecycleMode::PreserveActivatedOutput;
    const bool sharedTsOutput = m_plan.domainRole == MediaAvSyncDomainRole::SharedSourceOutput &&
        m_plan.sourceLifecycle && m_plan.sourceLifecycle->mode == MediaAvSourceLifecycleMode::FailSessionOnSourceLoss &&
        m_plan.members == MediaTranscodeStreamSet::AudioVideo && m_plan.projectMpegTsOutput.has_value();
    if (!contribution && !sharedTsOutput)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Source drain requires a planned source contribution or shared A/V MPEG-TS output"));
    return m_transitionService->beginSourceDrain(std::move(request));
}
::media::Status MediaAvSyncGroupRuntime::sealSourceDrainInput(std::uint64_t generation,
    MediaStreamKind stream, std::uint64_t ingressGeneration, std::uint64_t acceptedFrontier)
{
    return m_transitionService->sealSourceDrainInput(generation, stream, ingressGeneration, acceptedFrontier);
}
::media::Result<bool> MediaAvSyncGroupRuntime::acknowledgeSourceDrained(
    std::uint64_t generation, MediaStreamKind stream)
{
    return m_transitionService->acknowledgeSourceDrained(generation, stream);
}
std::optional<MediaAvSourceDrainSnapshot> MediaAvSyncGroupRuntime::sourceDrainSnapshot() const noexcept
{
    return m_transitionService->sourceDrainSnapshot();
}
::media::Status MediaAvSyncGroupRuntime::completeSourceDrain(std::uint64_t generation)
{
    const auto state = sourceDrainSnapshot();
    if (!state || state->request.playbackGeneration != generation || !state->complete())
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Source drain completion requires all sealed members to finish"));
    return requestReacquisition({generation, MediaAvReacquisitionReason::SourceDrained});
}
} // namespace media::ffmpeg::graph
