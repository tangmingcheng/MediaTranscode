#pragma once

#if defined(__linux__) && defined(MT_HAVE_RGA_CANVAS)
#include "internal/graph/runtime/capture/MediaCaptureInput.h"
#include "internal/graph/runtime/ffmpeg/platform/MediaRgaBuffer.h"
#include <unistd.h>

namespace media::ffmpeg::graph {

// Synchronous conversion detaches graph lifetime from the receiver's DMA ring.
class RgaCaptureFrames final {
public:
    Result<void> prepare(MediaCaptureInputFacts& facts)
    {
        AVBufferRef* raw = nullptr;
        int rc = av_hwdevice_ctx_create(&raw, AV_HWDEVICE_TYPE_RKMPP, nullptr, nullptr, 0);
        if (rc < 0) return Result<void>::failure(ErrorInfo::ffmpegFailure("capture RKMPP device", rc));
        BufferRefPtr device(raw);
        m_frames.reset(av_hwframe_ctx_alloc(device.get()));
        if (!m_frames) return Result<void>::failure(ErrorInfo::allocationFailed("capture RKMPP pool"));
        auto& pool = *reinterpret_cast<AVHWFramesContext*>(m_frames->data);
        pool.format = AV_PIX_FMT_DRM_PRIME;
        pool.sw_format = AV_PIX_FMT_NV12;
        pool.width = facts.width;
        pool.height = facts.height;
        // Allocate on demand under CaptureInputNode's per-frame payload credit.
        rc = av_hwframe_ctx_init(m_frames.get());
        if (rc < 0) return Result<void>::failure(ErrorInfo::ffmpegFailure("capture RKMPP pool initialization", rc));
        auto sample = allocate();
        if (!sample) return Result<void>::failure(sample.error());
        rga::ImportedBuffer target;
        auto status = rga::describe(*sample.value(), target);
        if (!status) return Result<void>::failure(status.error());
        status = target.finish(std::move(status));
        if (!status) return Result<void>::failure(status.error());
        const auto* drm = reinterpret_cast<const AVDRMFrameDescriptor*>(sample.value()->data[0]);
        m_bytes = static_cast<std::uint32_t>(drm->objects[0].size);
        facts.videoImageBytes = m_bytes;
        facts.hardwareSurfaceFormat = pool.sw_format;
        facts.pixelFormat = pool.format;
        return Result<void>::success();
    }

    Result<FramePtr> convert(const AVFrame& source, int fd) const
    {
        using Output = Result<FramePtr>;
        if (source.format != AV_PIX_FMT_BGR24 || source.linesize[0] <= 0 ||
            source.linesize[0] % 3 || fd < 0)
            return Output::failure(ErrorInfo::invalidArgument("capture RGA source layout"));
        const auto size = ::lseek(fd, 0, SEEK_END);
        if (size < 0) return Output::failure(ErrorInfo::ioFailure("capture DMA-BUF size", errno));
        if (size > INT_MAX || size < static_cast<std::int64_t>(source.linesize[0]) * source.height)
            return Output::failure(ErrorInfo::unsupported("capture DMA-BUF extent"));
        auto output = allocate();
        if (!output) return output;
        rga::ImportedBuffer src, dst;
        auto status = rga::describe(*output.value(), dst);
        if (!status) return Output::failure(status.error());
        const auto* drm = reinterpret_cast<const AVDRMFrameDescriptor*>(output.value()->data[0]);
        if (drm->objects[0].size != m_bytes)
            return Output::failure(ErrorInfo::invalidArgument("capture allocation differs from prepared surface"));
        src.handle = importbuffer_fd(fd, static_cast<int>(size));
        if (!src.handle) return Output::failure(ErrorInfo::hardwareUnavailable("capture RGA DMA-BUF import"));
        src.image = wrapbuffer_handle(src.handle, source.width, source.height,
            RK_FORMAT_BGR_888, source.linesize[0] / 3, source.height);
        status = rga::rgaStatus(imcvtcolor(src.image, dst.image, RK_FORMAT_BGR_888,
            RK_FORMAT_YCbCr_420_SP), "capture RGA BGR to NV12");
        status = dst.finish(src.finish(std::move(status)));
        if (!status) return Output::failure(status.error());
        const int rc = av_frame_copy_props(output.value().get(), &source);
        if (rc < 0) return Output::failure(ErrorInfo::ffmpegFailure("capture RGA frame properties", rc));
        return output;
    }

private:
    Result<FramePtr> allocate() const
    {
        auto frame = makeFrame();
        if (!frame) return Result<FramePtr>::failure(ErrorInfo::allocationFailed("capture hardware frame"));
        const int rc = av_hwframe_get_buffer(m_frames.get(), frame.get(), 0);
        if (rc < 0) return Result<FramePtr>::failure(ErrorInfo::ffmpegFailure("capture hardware frame allocation", rc));
        return Result<FramePtr>::success(std::move(frame));
    }

    BufferRefPtr m_frames;
    std::uint32_t m_bytes{};
};

} // namespace media::ffmpeg::graph
#endif