#include "internal/graph/nodes/sync/MediaAvOutputSchedulerNode.h"
#include "internal/graph/protocol/MediaProtocolOutputRuntimeAuthority.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"
#include "internal/graph/sync/MediaCanonicalLineage.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include <sstream>

namespace media::ffmpeg::graph {
void MediaAvOutputSchedulerNode::observeVideoProgressRelease(MediaAvAudioReleaseProof proof) noexcept
{
    const bool gap = proof == MediaAvAudioReleaseProof::SealedVideoGap;
    if (gap) {
        if (++m_gapAudioCommits > 1) return;
    } else {
        if (m_generationData->firstVideoProgressReleaseObserved) return;
        m_generationData->firstVideoProgressReleaseObserved = true;
    }
    try {
        const auto& progress = m_generationData->videoProgress;
        const auto& audio = m_generationData->audioHead;
        if (!progress || !audio) return;
        const auto dispatch = audio->canonicalDispatchTime();
        if (!dispatch) return;
        std::ostringstream out;
        out << (gap ? "av_scheduler_video_gap_release" : "av_scheduler_video_progress_release")
            << " node=" << nodeId().value
            << " generation=" << progress->generation
            << " audio_sequence=" << audio->canonical()->canonicalSequence().value()
            << " audio_canonical_dispatch_ns=" << dispatch.value().nanoseconds()
            << " video_canonical_lower_bound_ns=" << progress->followingAccessUnitsLowerBound.nanoseconds()
            << " observed_after_output_commit=1";
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
            MediaGraphDiagnosticPhase::RuntimeNode, out.str());
    } catch (...) {}
}

void MediaAvOutputSchedulerNode::logVideoGapSummary() const noexcept
{
    if (!m_group || m_group->plan().video.gapPolicy != MediaVideoGapPolicy::SealGridAtAudioRelease) return;
    try {
        std::ostringstream out;
        out << "av_scheduler_video_gap_summary node=" << nodeId().value
            << " gap_audio_commits=" << m_gapAudioCommits
            << " skipped_grid_points=" << m_group->skippedVideoGridPoints();
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
            MediaGraphDiagnosticPhase::RuntimeNode, out.str());
    } catch (...) {}
}

::media::Result<MediaAvAudioReleaseProof> MediaAvOutputSchedulerNode::authorizeAudioWithoutVideo(
    const MediaPlaybackEpoch& epoch, MediaRunningTime canonical, MediaRunningTime dispatch) const
{
    using Proof = MediaAvAudioReleaseProof;
    using Result = ::media::Result<Proof>;
    const auto& progress = m_generationData->videoProgress;
    if (!progress || progress->generation != epoch.generation)
        return Result::failure(::media::ErrorInfo::invalidArgument("Missing current video completion evidence"));
    auto bound = epoch.mapCanonicalToMaster(progress->followingAccessUnitsLowerBound);
    if (!bound) return Result::failure(bound.error());
    if (dispatch < bound.value()) return Result::success(Proof::EncodedVideo);
    if (m_group->plan().video.gapPolicy != MediaVideoGapPolicy::SealGridAtAudioRelease)
        return Result::success(Proof::None);
    const auto* committed = std::get_if<MediaOutputAccessUnitIdentity>(&progress->timeline);
    if (!committed) return Result::failure(::media::ErrorInfo::invalidArgument(
        "RTP display grid progress lacks an output identity"));
    auto sealed = m_group->sealVideoGridThrough(progress->generation, *committed, canonical);
    if (!sealed) return Result::failure(sealed.error());
    return Result::success(sealed.value() ? Proof::SealedVideoGap : Proof::None);
}

::media::Result<std::optional<MediaAvSchedulerVideoProgress>>
MediaAvOutputSchedulerNode::prepareVideoProgress(const MediaCanonicalAccessUnitBuffer& unit) const
{
    using Result = ::media::Result<std::optional<MediaAvSchedulerVideoProgress>>;
    if (unit.stream() != MediaScheduledStream::Video) return Result::success(std::nullopt);
    const auto& previous = m_generationData->videoProgress;
    auto dispatch = unit.canonicalDispatch();
    if (!dispatch) return Result::failure(dispatch.error());
    if (previous && (previous->generation != unit.generation() ||
        !sameMediaCanonicalTimelineIdentity(previous->timeline, unit.lineage()->identity) ||
        dispatch.value() < previous->followingAccessUnitsLowerBound ||
        (unit.decodeProgress() && unit.decodeProgress()->followingAccessUnitsLowerBound <
            previous->followingAccessUnitsLowerBound)))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video AU contradicts committed encoded progress"));
    if (!unit.decodeProgress()) return Result::success(previous);
    return Result::success(MediaAvSchedulerVideoProgress{
        unit.generation(), unit.lineage()->identity, unit.decodeProgress()->followingAccessUnitsLowerBound});
}
}
