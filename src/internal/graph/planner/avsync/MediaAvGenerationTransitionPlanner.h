#pragma once

#include "internal/graph/planner/avsync/MediaAvGenerationTransitionPlan.h"
#include "internal/graph/planner/realtime/MediaRealtimeProtocolOutputPlan.h"
#include "internal/graph/model/MediaAvSyncSourceClockMode.h"
#include "internal/graph/model/MediaVideoStartupReadiness.h"
#include "internal/graph/model/MediaTranscodeParameters.h"

namespace media::ffmpeg::graph {

struct MediaPipelinePlan;

class MediaAvGenerationTransitionPlanner final {
public:
    static ::media::Result<std::size_t> sourceContributionStorageBytes(
        MediaAvSyncSourceClockMode sourceClockMode, MediaBranchMode audioBranchMode,
        bool videoFilterActive, MediaVideoStartupReadiness videoReadiness, bool selectedAudio);

    static ::media::Result<MediaAvGenerationTransitionPlan> planSourceContribution(
        MediaAvSyncSourceClockMode sourceClockMode,
        MediaBranchMode audioBranchMode,
        bool videoFilterActive,
        MediaVideoStartupReadiness videoReadiness,
        MediaRunningTime acknowledgementTimeout, bool selectedAudio);

    static MediaAvGenerationTransitionPlan plan(
        const MediaRealtimeAvProtocolOutput& output,
        MediaAvSyncSourceClockMode sourceClockMode,
        MediaBranchMode audioBranchMode,
        const MediaPipelinePlan& video, MediaVideoStartupReadiness readiness, std::size_t presentationCount,
        MediaRunningTime acknowledgementTimeout);
};

} // namespace media::ffmpeg::graph
