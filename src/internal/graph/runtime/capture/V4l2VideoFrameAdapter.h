#pragma once

#ifdef __linux__
#include "internal/graph/runtime/capture/V4l2CaptureBuffers.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"

namespace media::ffmpeg::graph {

inline constexpr AVRational v4l2CaptureTimeBase{1, AV_TIME_BASE};

Result<AVPixelFormat> v4l2PackedPixelFormat(const v4l2_pix_format_mplane& layout);
Result<FramePtr> wrapV4l2PackedVideoFrame(std::unique_ptr<V4l2CapturedFrame> capture);

} // namespace media::ffmpeg::graph
#endif
