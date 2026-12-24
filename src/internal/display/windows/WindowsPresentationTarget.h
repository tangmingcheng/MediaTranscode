#pragma once

#include "internal/graph/nodes/video/VideoPresentationNode.h"

namespace media::ffmpeg::graph {
struct MediaPacketPresentationSource;
}

namespace media::display {

Result<std::unique_ptr<ffmpeg::graph::VideoPresentationTarget>> planWindowsPresentation(
    const std::string& port, const ffmpeg::graph::MediaPacketPresentationSource& source);

} // namespace media::display
