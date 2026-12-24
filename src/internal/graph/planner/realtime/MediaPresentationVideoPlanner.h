#pragma once
#include "MediaPresentationSurface.h"

#include "internal/graph/planner/MediaPipelinePlanner.h"
#include "internal/graph/planner/video/MediaVideoSourcePlan.h"

namespace media::ffmpeg::graph {

struct MediaPresentationVideoPlan final {
    MediaHardwareDescriptor target;
    MediaVideoSourcePlan video;
};

class MediaPresentationVideoPlanner final {
public:
    static Result<MediaPresentationVideoPlan> select(const MediaInputVideoStreamInfo& stream,
        const MediaVideoSourceTiming& timing);
    static Result<MediaPresentationSurface> verifySurface(MediaVideoSourcePlan& plan, AVFrame& first,
        const MediaInputVideoStreamInfo& stream, AVRational packetTimeBase,
        const MediaHardwareDescriptor& target, const MediaVideoSourceTiming& timing);
};

} // namespace media::ffmpeg::graph
