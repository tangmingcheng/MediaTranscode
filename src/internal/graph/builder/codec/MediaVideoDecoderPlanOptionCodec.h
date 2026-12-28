#pragma once

#include "internal/graph/core/MediaNodeOptions.h"
#include "internal/graph/planner/video/MediaPipelineStagePlan.h"

namespace media::ffmpeg::graph {

// Serializes a selected decoder without requiring an encoder or constructing a DAG.
class MediaVideoDecoderPlanOptionCodec final {
public:
    static ::media::Result<MediaNodeOptions> encode(const MediaPipelineStagePlan& decoder);
private:
    MediaVideoDecoderPlanOptionCodec() = delete;
};

} // namespace media::ffmpeg::graph
