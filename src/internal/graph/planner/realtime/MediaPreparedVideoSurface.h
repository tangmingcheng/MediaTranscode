#pragma once

#include "MediaRealtimeInputPlanner.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoFrameReadiness.h"
#include "internal/graph/planner/video/MediaVideoSourcePlan.h"

namespace media::ffmpeg::graph {

struct MediaRtpPreparedSurface final {
    ::media::ffmpeg::FramePtr frame;
    MediaVideoFrameReadiness readiness;

    static ::media::Result<MediaRtpPreparedSurface> prepare(
        MediaVideoSourcePlan& plan, AVFrame& firstFrame,
        const std::shared_ptr<MediaPreparationMemoryResource>& resource,
        const MediaRealtimeRawInputPlan& raw, const MediaHardwareDescriptor& target,
        const MediaVideoSourceTiming& timing);
};

} // namespace media::ffmpeg::graph
