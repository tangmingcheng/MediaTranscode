#pragma once

#include "internal/graph/runtime/buffer/MediaBuffer.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "media_transcode/Result.h"

#include <cstdint>
#include <optional>

namespace media::ffmpeg::graph {

enum class MediaControlBufferKind {
    Unknown,
    Eof,
    Flush,
    Abort,
    EndGeneration,
    DrainDecoder
};

enum class MediaControlBufferFlow {
    Continue,
    Terminal
};

class MediaControlBuffer final : public MediaBuffer {
public:
    explicit MediaControlBuffer(MediaControlBufferKind kind);
    MediaControlBuffer(
        MediaControlBufferKind kind,
        std::uint64_t generation);

    MediaBufferType type() const noexcept override;
    std::optional<std::uint64_t> payloadFootprintBytes() const noexcept override;
    MediaControlBufferKind controlKind() const noexcept;
    std::optional<MediaControlBufferFlow> flow() const noexcept;
    std::optional<std::uint64_t> generation() const noexcept;

private:
    void initialize(MediaControlBufferKind kind);

    MediaControlBufferKind m_kind = MediaControlBufferKind::Unknown;
    std::optional<std::uint64_t> m_generation;
};

struct MediaControlBufferClassification final {
    const MediaControlBuffer* control;
    MediaControlBufferKind kind;
    MediaControlBufferFlow flow;
};

::media::Result<MediaControlBufferClassification>
classifyMediaControlBuffer(const MediaBufferRef& buffer);

// Local to a video packet FIFO. Ingress generations, unlike sync groups, start at zero.
const MediaControlBuffer* mediaDecoderDrain(const MediaBufferRef& buffer) noexcept;

// Empty for non-EndGeneration buffers; malformed matching controls fail.
::media::Result<std::optional<std::uint64_t>>
mediaEndGeneration(const MediaBufferRef& buffer);

} // namespace media::ffmpeg::graph
