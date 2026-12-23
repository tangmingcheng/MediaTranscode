#pragma once

#include "internal/graph/nodes/video/VideoPresentationNode.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"

namespace media::display {
Result<std::unique_ptr<ffmpeg::graph::VideoPresentationTarget>> planDrmPresentation(
    const std::string& portId, int width, int height, AVPixelFormat format);
} // namespace media::display
