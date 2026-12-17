#include "internal/graph/runtime/capture/V4l2VideoFrameAdapter.h"

#ifdef __linux__
extern "C" {
#include <libavutil/imgutils.h>
}

#include <limits>

namespace media::ffmpeg::graph {

Result<AVPixelFormat> v4l2PackedPixelFormat(const v4l2_pix_format_mplane& layout)
{
    using Format = Result<AVPixelFormat>;
    if (layout.num_planes != 1 || layout.field != V4L2_FIELD_NONE)
        return Format::failure(ErrorInfo::unsupported("capture requires a progressive packed video plane"));
    switch (layout.pixelformat) {
    case V4L2_PIX_FMT_BGR24: return Format::success(AV_PIX_FMT_BGR24);
    case V4L2_PIX_FMT_RGB24: return Format::success(AV_PIX_FMT_RGB24);
    case V4L2_PIX_FMT_YUYV: return Format::success(AV_PIX_FMT_YUYV422);
    case V4L2_PIX_FMT_UYVY: return Format::success(AV_PIX_FMT_UYVY422);
    default: return Format::failure(ErrorInfo::unsupported("unsupported packed V4L2 pixel format"));
    }
}

Result<FramePtr> wrapV4l2PackedVideoFrame(std::unique_ptr<V4l2CapturedFrame> capture)
{
    using Wrapped = Result<FramePtr>;
    if (!capture) return Wrapped::failure(ErrorInfo::invalidArgument("missing captured video frame"));
    const auto& layout = capture->layout();
    if (capture->planes().size() != 1) {
        return Wrapped::failure(ErrorInfo::ioFailure("captured buffer must contain one packed video plane"));
    }
    auto pixelFormat = v4l2PackedPixelFormat(layout);
    if (!pixelFormat) return Wrapped::failure(pixelFormat.error());
    const auto format = pixelFormat.value();
    const auto stride = layout.plane_fmt[0].bytesperline;
    if (av_image_check_size(layout.width, layout.height, 0, nullptr) < 0 ||
        stride > std::numeric_limits<int>::max()) {
        return Wrapped::failure(ErrorInfo::invalidArgument("capture dimensions exceed AVFrame limits"));
    }
    const int rowBytes = av_image_get_linesize(format, static_cast<int>(layout.width), 0);
    const auto bytes = capture->planes().front();
    if (rowBytes <= 0 || stride < static_cast<unsigned>(rowBytes) ||
        bytes.size() < std::uint64_t(layout.height - 1) * stride + rowBytes) {
        return Wrapped::failure(ErrorInfo::ioFailure("captured plane does not cover its declared rows"));
    }
    if ((capture->flags() & V4L2_BUF_FLAG_TIMESTAMP_MASK) != V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC) {
        return Wrapped::failure(ErrorInfo::unsupported("capture frame lacks a monotonic timestamp"));
    }
    const auto stamp = capture->timestamp();
    if (stamp.tv_sec < 0 || stamp.tv_usec < 0 || stamp.tv_usec >= AV_TIME_BASE ||
        stamp.tv_sec > (std::numeric_limits<std::int64_t>::max() - stamp.tv_usec) / AV_TIME_BASE) {
        return Wrapped::failure(ErrorInfo::ioFailure("invalid V4L2 capture timestamp"));
    }
    FramePtr frame(av_frame_alloc());
    if (!frame) return Wrapped::failure(ErrorInfo::allocationFailed("cannot allocate captured AVFrame"));
    auto* data = reinterpret_cast<uint8_t*>(const_cast<std::byte*>(bytes.data()));
    auto release = [](void* owner, uint8_t*) { delete static_cast<V4l2CapturedFrame*>(owner); };
    frame->buf[0] = av_buffer_create(data, bytes.size(), release, capture.get(), AV_BUFFER_FLAG_READONLY);
    if (!frame->buf[0]) return Wrapped::failure(ErrorInfo::allocationFailed("cannot retain V4L2 frame"));
    capture.release();
    frame->data[0] = data;
    frame->linesize[0] = static_cast<int>(stride);
    frame->width = static_cast<int>(layout.width);
    frame->height = static_cast<int>(layout.height);
    frame->format = format;
    // Every complete packed raw picture is independently presentable.
    frame->flags |= AV_FRAME_FLAG_KEY;
    frame->time_base = v4l2CaptureTimeBase;
    frame->pts = static_cast<std::int64_t>(stamp.tv_sec) * AV_TIME_BASE + stamp.tv_usec;
    return Wrapped::success(std::move(frame));
}

} // namespace media::ffmpeg::graph
#endif
