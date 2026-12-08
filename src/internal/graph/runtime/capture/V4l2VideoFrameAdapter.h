#pragma once

#ifdef __linux__
#include "internal/graph/runtime/capture/V4l2CaptureBuffers.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"

namespace media::ffmpeg::graph {

Result<AVPixelFormat> v4l2PackedPixelFormat(std::uint32_t fourcc);
Result<FramePtr> wrapV4l2PackedVideoFrame(std::unique_ptr<V4l2CapturedFrame> capture);

} // namespace media::ffmpeg::graph
#endif
