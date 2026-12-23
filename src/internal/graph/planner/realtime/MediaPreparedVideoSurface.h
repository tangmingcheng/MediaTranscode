#pragma once

#include "MediaRealtimeInputPlanner.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoFrameReadiness.h"
#include "internal/graph/planner/video/MediaVideoSourcePlan.h"

namespace media::ffmpeg::graph {

struct MediaPreparedVideoSurface final {
    ::media::ffmpeg::FramePtr frame;
    MediaVideoFrameReadiness readiness;

    static ::media::Result<MediaPreparedVideoSurface> prepare(
        MediaVideoSourcePlan& plan, AVFrame& firstFrame,
        const std::shared_ptr<MediaPreparationMemoryResource>& resource,
        const MediaInputVideoStreamInfo& stream, AVRational packetTimeBase,
        const MediaHardwareDescriptor& target,
        const MediaVideoSourceTiming& timing);
};

} // namespace media::ffmpeg::graph
