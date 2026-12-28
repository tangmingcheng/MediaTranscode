#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "internal/graph/runtime/buffer/MediaBuffer.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoFrameReadiness.h"
#include "internal/graph/model/MediaPacketSourceTiming.h"
#include <optional>

extern "C" {
#include <libavutil/frame.h>
}

namespace media::ffmpeg::graph {

struct MediaOwnedVideoFrame final {
    ::media::ffmpeg::FramePtr frame;
    std::optional<MediaVideoFrameReadiness> readiness;
    std::optional<std::int64_t> videoIngressNs;
};
class FFmpegFrameBuffer : public MediaBuffer {
public:
    FFmpegFrameBuffer(::media::ffmpeg::FramePtr frame, std::uint64_t logicalPayloadBytes);

    MediaBufferType type() const noexcept override;
    std::optional<std::uint64_t> payloadFootprintBytes() const noexcept override;

    // Geometry is immutable after wrapping; geometry changes require a new wrapper.
    AVFrame* frame() noexcept;
    const AVFrame* frame() const noexcept;
    MediaOwnedVideoFrame takeFrame() noexcept;
    ::media::Status bindVideoIngress(std::int64_t receivedAtNs);
    std::optional<std::int64_t> videoIngressNs() const noexcept { return m_videoIngressNs; }
    ::media::Status bindCaptureClock(std::uint64_t generation);
    const std::optional<MediaPacketSourceTiming>& captureTiming() const noexcept { return m_captureTiming; }
    ::media::Status setReadiness(MediaVideoFrameReadiness readiness);
    const MediaVideoFrameReadiness* readiness() const noexcept
    { return m_readiness ? &*m_readiness : nullptr; }

protected:
    std::optional<MediaVideoFrameReadiness> m_readiness;
    ::media::ffmpeg::FramePtr m_frame;

private:
    const std::uint64_t m_logicalPayloadBytes;
    std::optional<MediaPacketSourceTiming> m_captureTiming;
    std::optional<std::int64_t> m_videoIngressNs;
};

} // namespace media::ffmpeg::graph
