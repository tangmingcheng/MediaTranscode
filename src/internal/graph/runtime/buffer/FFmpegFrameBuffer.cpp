#include "internal/graph/runtime/buffer/FFmpegFrameBuffer.h"

#include <utility>

namespace media::ffmpeg::graph {

FFmpegFrameBuffer::FFmpegFrameBuffer(::media::ffmpeg::FramePtr frame, std::uint64_t logicalPayloadBytes)
    : m_frame(std::move(frame))
    , m_logicalPayloadBytes(logicalPayloadBytes)
{
    setPayloadKind(MediaPayloadKind::Frame);
    if (m_frame && (m_frame->flags & AV_FRAME_FLAG_KEY)) {
        addFlags(MediaBufferFlag::KeyFrame);
    }
}

MediaBufferType FFmpegFrameBuffer::type() const noexcept
{
    return MediaBufferType::Frame;
}

std::optional<std::uint64_t> FFmpegFrameBuffer::payloadFootprintBytes() const noexcept
{
    return m_frame ? std::optional<std::uint64_t>{m_logicalPayloadBytes} : std::nullopt;
}

AVFrame* FFmpegFrameBuffer::frame() noexcept
{
    return m_frame.get();
}

const AVFrame* FFmpegFrameBuffer::frame() const noexcept
{
    return m_frame.get();
}

::media::Status FFmpegFrameBuffer::bindVideoIngress(std::int64_t receivedAtNs)
{
    if (!m_frame || streamKind() != MediaStreamKind::Video || m_videoIngressNs || receivedAtNs <= 0)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Invalid or repeated video ingress time"));
    m_videoIngressNs = receivedAtNs;
    return ::media::Status::success();
}

::media::Status FFmpegFrameBuffer::bindCaptureClock(std::uint64_t generation)
{
    if (!m_frame || m_captureTiming || !generation || m_frame->pts == AV_NOPTS_VALUE ||
        m_frame->duration <= 0 || m_frame->time_base.num <= 0 || m_frame->time_base.den <= 0)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Invalid capture clock evidence"));
    const AVRational ns{1, 1000000000};
    const auto pts = av_rescale_q(m_frame->pts, m_frame->time_base, ns);
    const auto duration = av_rescale_q(m_frame->duration, m_frame->time_base, ns);
    if (pts < 0 || duration <= 0)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Capture time exceeds clock range"));
    m_captureTiming = MediaPacketSourceTiming{pts, std::nullopt, MediaSourceClockReadiness::Locked, generation, duration};
    return ::media::Status::success();
}

MediaOwnedVideoFrame FFmpegFrameBuffer::takeFrame() noexcept
{
    return {std::move(m_frame), std::exchange(m_readiness, std::nullopt),
        std::exchange(m_videoIngressNs, std::nullopt)};
}

::media::Status FFmpegFrameBuffer::setReadiness(MediaVideoFrameReadiness readiness)
{
    if (!m_frame || m_readiness)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Frame readiness is absent or already bound"));
    m_readiness.emplace(std::move(readiness));
    return ::media::Status::success();
}
} // namespace media::ffmpeg::graph
