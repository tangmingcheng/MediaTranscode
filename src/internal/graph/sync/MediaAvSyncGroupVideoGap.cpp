#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"

#include "internal/graph/runtime/threading/MediaNodeWakeup.h"
#include "internal/graph/sync/MediaCanonicalLineage.h"

namespace media::ffmpeg::graph {

::media::Status MediaAvSyncGroupRuntime::bindVideoGapScheduler(const std::shared_ptr<MediaNodeWakeup>& wakeup)
{
    std::lock_guard lock(m_sharedRtpMutex);
    if (!wakeup || m_plan.video.gapPolicy != MediaVideoGapPolicy::SealGridAtAudioRelease ||
        (!m_videoGapScheduler.expired() && m_videoGapScheduler.lock() != wakeup))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "RTP video gap requires one planned output scheduler"));
    m_videoGapScheduler = wakeup;
    return ::media::Status::success();
}

void MediaAvSyncGroupRuntime::observeRtpVideoLoss(
    std::uint64_t ingressGeneration, std::uint64_t firstAfterLoss) noexcept
{
    if (m_plan.video.gapPolicy != MediaVideoGapPolicy::SealGridAtAudioRelease) return;
    std::unique_lock lock(m_sharedRtpMutex);
    if ((m_sharedRtpClock && m_sharedRtpClock->video.generation > ingressGeneration) ||
        (m_videoLoss && (m_videoLoss->ingressGeneration > ingressGeneration ||
            (m_videoLoss->ingressGeneration == ingressGeneration && m_videoLoss->firstAfterLoss >= firstAfterLoss))))
        return;
    m_videoLoss = VideoLoss{ingressGeneration, firstAfterLoss, std::nullopt};
    if (!m_sharedRtpClock || m_sharedRtpClock->video.generation != ingressGeneration) return;
    m_videoLoss->playbackGeneration = m_sharedRtpClock->generation;
    if (!m_sharedRtpClockLocked) return;
    auto wakeup = m_videoGapScheduler.lock();
    lock.unlock();
    if (wakeup) wakeup->notify();
}

::media::Result<bool> MediaAvSyncGroupRuntime::admitVideoGridPoint(
    const MediaCanonicalLineage& point, MediaSourceAccessUnitSequence sourceSequence)
{
    using Result = ::media::Result<bool>;
    const auto* output = std::get_if<MediaOutputAccessUnitIdentity>(&point.identity);
    if (m_plan.video.gapPolicy != MediaVideoGapPolicy::SealGridAtAudioRelease || !output ||
        output->stream != MediaScheduledStream::Video || output->outputIdentity.view() != m_key.value() ||
        point.decodeOrder != MediaDecodeOrderMode::PresentationOrderNoReorder ||
        (point.decode && *point.decode != point.presentation) || !sourceSequence.value() || !output->outputSequence.value())
        return Result::failure(::media::ErrorInfo::invalidArgument("Invalid shared display grid identity or order"));

    std::lock_guard lock(m_sharedRtpMutex);
    if (!m_videoGrid || point.generation > m_videoGrid->generation)
        m_videoGrid = VideoGrid{point.generation, 0, std::nullopt};
    auto& grid = *m_videoGrid;
    if (point.generation != grid.generation || output->outputSequence.value() <= grid.lastIssued)
        return Result::failure(::media::ErrorInfo::invalidArgument("RTP video grid generation or sequence regressed"));
    if (grid.sealedThrough && point.presentation <= *grid.sealedThrough) {
        ++m_skippedGridPoints;
        return Result::success(false);
    }
    // Publish before any queue, filter or encoder can own this interval.
    // A delayed pre-loss picture must not end a later recovery wait.
    grid.lastIssued = output->outputSequence.value();
    if (m_videoLoss && m_videoLoss->playbackGeneration == point.generation &&
        sourceSequence.value() >= m_videoLoss->firstAfterLoss)
        m_videoLoss.reset();
    return Result::success(true);
}

::media::Result<bool> MediaAvSyncGroupRuntime::sealVideoGridThrough(
    std::uint64_t generation, const MediaOutputAccessUnitIdentity& committed, MediaRunningTime audioDispatch)
{
    using Result = ::media::Result<bool>;
    if (m_plan.video.gapPolicy != MediaVideoGapPolicy::SealGridAtAudioRelease ||
        committed.stream != MediaScheduledStream::Video || committed.outputIdentity.view() != m_key.value())
        return Result::failure(::media::ErrorInfo::invalidArgument("RTP video gap does not belong to this output"));
    std::lock_guard lock(m_sharedRtpMutex);
    if (!m_videoLoss || m_videoLoss->playbackGeneration != generation ||
        !m_sharedRtpClockLocked || !m_sharedRtpClock || m_sharedRtpClock->generation != generation ||
        m_videoLoss->ingressGeneration != m_sharedRtpClock->video.generation ||
        !m_videoGrid || m_videoGrid->generation != generation)
        return Result::success(false);
    // The prepared completion contract covers all submissions in order.
    // Equality rules out every in-flight frame, including pending publication.
    auto& grid = *m_videoGrid;
    if (committed.outputSequence.value() < grid.lastIssued) return Result::success(false);
    if (committed.outputSequence.value() != grid.lastIssued || !grid.lastIssued ||
        (grid.sealedThrough && audioDispatch < *grid.sealedThrough))
        return Result::failure(::media::ErrorInfo::invalidArgument("Invalid RTP video gap commit frontier"));
    grid.sealedThrough = audioDispatch;
    return Result::success(true);
}

std::optional<MediaRunningTime> MediaAvSyncGroupRuntime::sealedVideoThrough(
    std::uint64_t generation) noexcept
{
    if (m_plan.video.gapPolicy != MediaVideoGapPolicy::SealGridAtAudioRelease)
        return std::nullopt;
    std::lock_guard lock(m_sharedRtpMutex);
    if (!m_videoGrid || m_videoGrid->generation != generation) return std::nullopt;
    return m_videoGrid->sealedThrough;
}

std::uint64_t MediaAvSyncGroupRuntime::skippedVideoGridPoints() noexcept
{
    std::lock_guard lock(m_sharedRtpMutex);
    return m_skippedGridPoints;
}

} // namespace media::ffmpeg::graph
