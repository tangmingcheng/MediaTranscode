#pragma once

#ifdef __linux__
#include "media_transcode/Result.h"

#include <linux/videodev2.h>

namespace media::ffmpeg::graph {

struct RkHdmiVideoSignal {
    v4l2_bt_timings timings;
    v4l2_pix_format_mplane layout;
};

// Read the current wire timing and negotiated memory layout from the session fd.
Result<RkHdmiVideoSignal> probeRkHdmiVideoSignal(int videoDescriptor);

} // namespace media::ffmpeg::graph
#endif
