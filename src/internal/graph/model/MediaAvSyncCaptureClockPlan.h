#pragma once

#include "internal/graph/model/MediaGraphTypes.h"

namespace media::ffmpeg::graph {
struct MediaAvSyncCaptureClockPlan {
    MediaRational videoTimeBase;
    MediaRational audioTimeBase;
    bool operator==(const MediaAvSyncCaptureClockPlan&) const = default;
};
} // namespace media::ffmpeg::graph
