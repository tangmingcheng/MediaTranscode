#pragma once

#include "internal/graph/planner/realtime/MediaPreparedInputRetentionPlan.h"

namespace media::ffmpeg::graph {
struct MediaCaptureInputFacts;

::media::Result<MediaPreparedInputRetentionPlan> planCaptureStartupRetention(
    const MediaCaptureInputFacts& capture, const MediaPreparedInputPayloadEnvelope& payload);
}
