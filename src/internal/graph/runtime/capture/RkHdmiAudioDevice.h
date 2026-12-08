#pragma once

#ifdef __linux__
#include "media_transcode/Result.h"

namespace media::ffmpeg::graph {

// Resolves the board's HDMI input sound-card alias to its unique capture PCM.
Result<std::string> resolveRkHdmiCapturePcm();
}
#endif
