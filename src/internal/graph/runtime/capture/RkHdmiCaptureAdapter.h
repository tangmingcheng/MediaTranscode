#pragma once

#ifdef __linux__
#include "internal/graph/runtime/capture/MediaCaptureInput.h"

namespace media::ffmpeg::graph {

Result<std::unique_ptr<MediaCaptureInput>> openRkHdmiCapture(const std::string& deviceId);

} // namespace media::ffmpeg::graph
#endif
