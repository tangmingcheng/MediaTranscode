#pragma once

#ifdef __linux__
#include "media_transcode/Result.h"

#include <linux/videodev2.h>

namespace media::ffmpeg::graph {

// Owns one independently opened capture session. Buffer mappings cannot outlive it.
class V4l2CaptureDevice {
public:
    virtual ~V4l2CaptureDevice() = default;
    virtual int descriptor() const noexcept = 0;
    virtual const v4l2_pix_format_mplane& layout() const noexcept = 0;
    virtual Result<void> checkSourceEvents() const = 0;
};

} // namespace media::ffmpeg::graph
#endif
