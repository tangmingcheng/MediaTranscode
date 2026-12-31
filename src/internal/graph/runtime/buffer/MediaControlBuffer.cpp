#include "internal/graph/runtime/buffer/MediaControlBuffer.h"

namespace media::ffmpeg::graph {

MediaControlBuffer::MediaControlBuffer(MediaControlBufferKind kind)
    : m_kind(kind)
{
    initialize(kind);
}

MediaControlBuffer::MediaControlBuffer(
    MediaControlBufferKind kind,
    std::uint64_t generation)
    : m_kind(kind)
    , m_generation(generation)
{
    initialize(kind);
}

void MediaControlBuffer::initialize(MediaControlBufferKind kind)
{
    setPayloadKind(MediaPayloadKind::ControlSignal);
    setStreamKind(MediaStreamKind::Control);

    if (kind == MediaControlBufferKind::Eof) {
        addFlags(MediaBufferFlag::Eof);
    } else if (kind == MediaControlBufferKind::Flush) {
        addFlags(MediaBufferFlag::Flush);
    }
}

MediaBufferType MediaControlBuffer::type() const noexcept
{
    return MediaBufferType::Control;
}

std::optional<std::uint64_t> MediaControlBuffer::payloadFootprintBytes() const noexcept
{
    // These typed signals own no media payload. Their fixed object storage and
    // FIFO slot remain charged separately by the existing owner/queue contracts.
    // Unknown or malformed controls must not gain admission through this fact.
    if (payloadKind() != MediaPayloadKind::ControlSignal || streamKind() != MediaStreamKind::Control || !flow())
        return std::nullopt;
    return std::uint64_t{0};
}

MediaControlBufferKind MediaControlBuffer::controlKind() const noexcept
{
    return m_kind;
}

std::optional<MediaControlBufferFlow>
MediaControlBuffer::flow() const noexcept
{
    switch (m_kind) {
    case MediaControlBufferKind::Eof:
        return isEof() && !isFlush()
            ? std::optional(MediaControlBufferFlow::Terminal)
            : std::nullopt;
    case MediaControlBufferKind::Flush:
        return isFlush() && !isEof()
            ? std::optional(MediaControlBufferFlow::Continue)
            : std::nullopt;
    case MediaControlBufferKind::Abort:
        return !isEof() && !isFlush()
            ? std::optional(MediaControlBufferFlow::Terminal)
            : std::nullopt;
    case MediaControlBufferKind::EndGeneration:
        return !isEof() && !isFlush() && m_generation && *m_generation != 0
            ? std::optional(MediaControlBufferFlow::Continue)
            : std::nullopt;
    case MediaControlBufferKind::DrainDecoder:
        return !isEof() && !isFlush() && m_generation
            ? std::optional(MediaControlBufferFlow::Continue)
            : std::nullopt;
    case MediaControlBufferKind::Unknown:
        return std::nullopt;
    }
    return std::nullopt;
}

std::optional<std::uint64_t>
MediaControlBuffer::generation() const noexcept
{
    return m_generation;
}

::media::Result<MediaControlBufferClassification>
classifyMediaControlBuffer(const MediaBufferRef& buffer)
{
    using Result =
        ::media::Result<MediaControlBufferClassification>;
    const auto* control =
        dynamic_cast<const MediaControlBuffer*>(buffer.get());
    if (!buffer || !control ||
        buffer->type() != MediaBufferType::Control ||
        buffer->payloadKind() != MediaPayloadKind::ControlSignal ||
        buffer->streamKind() != MediaStreamKind::Control) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Control classification requires an exact control buffer"));
    }
    const auto flow = control->flow();
    if (!flow) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Control kind and buffer flags are inconsistent"));
    }
    return Result::success(MediaControlBufferClassification{
        control, control->controlKind(), *flow});
}

const MediaControlBuffer* mediaDecoderDrain(const MediaBufferRef& buffer) noexcept
{
    const auto* control = dynamic_cast<const MediaControlBuffer*>(buffer.get());
    return control && control->controlKind() == MediaControlBufferKind::DrainDecoder
        ? control : nullptr;
}

::media::Result<std::optional<std::uint64_t>> mediaEndGeneration(const MediaBufferRef& buffer)
{
    using Result = ::media::Result<std::optional<std::uint64_t>>;
    const auto* control = dynamic_cast<const MediaControlBuffer*>(buffer.get());
    if (!control || control->controlKind() != MediaControlBufferKind::EndGeneration)
        return Result::success(std::nullopt);
    auto classification = classifyMediaControlBuffer(buffer);
    if (!classification) return Result::failure(classification.error());
    return Result::success(control->generation());
}

} // namespace media::ffmpeg::graph
