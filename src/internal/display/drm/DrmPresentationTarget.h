#pragma once

#include "internal/graph/nodes/video/VideoPresentationNode.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"

namespace media::display {
class DrmPortLease;
Result<std::unique_ptr<ffmpeg::graph::VideoPresentationTarget>> planDrmPresentation(
    std::unique_ptr<DrmPortLease> lease, int width, int height, AVPixelFormat format);
} // namespace media::display
