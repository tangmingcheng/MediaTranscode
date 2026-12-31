#pragma once

#include "internal/graph/planner/realtime/MediaRealtimeVideoRuntimePlan.h"
#include "internal/graph/planner/realtime/MediaPreparedEmissionResolver.h"
#include "media_transcode/Result.h"

namespace media::ffmpeg::graph {

struct MediaRealtimeRtpTranscodePlanningDraft;
struct MediaRealtimeRtpTranscodeRequest;
struct MediaRealtimeOutputPlanningDraft;

class MediaRealtimeVideoRuntimePlanner final {
public:
    static ::media::Result<MediaEdgePolicy> planSchedulerInput(
        MediaGraphQueueParameters queues, const MediaRealtimeVideoStartupPlan& startup,
        const MediaRealtimeVideoTimingPlan& timing, const MediaRealtimeVideoSchedulingPlan& schedule);
    static ::media::Result<MediaRealtimeVideoRuntimePlan> plan(
        MediaRealtimeRtpTranscodePlanningDraft& outer,
        MediaRealtimeOutputPlanningDraft output,
        const MediaRealtimeRtpTranscodeRequest& request,
        MediaRational sourceTimeBase,
        MediaRational outputFrameRate,
        const MediaPreparedRealtimeEmissionSet& preparedEmission,
        const std::optional<MediaRtspPublicationPlan>& publication, std::uint64_t replayPictures);

private:
    MediaRealtimeVideoRuntimePlanner() = delete;
};

} // namespace media::ffmpeg::graph
