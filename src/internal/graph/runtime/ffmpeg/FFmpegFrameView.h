#pragma once

#include "internal/graph/runtime/buffer/FFmpegFrameBuffer.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include <cstdint>
#include <optional>

namespace media::ffmpeg::graph {

struct MediaCanonicalLineage;
struct MediaVideoDisplayLineage;

class FFmpegFrameView final {
public:
    static AVFrame* writableFrame(const MediaBufferRef& buffer) noexcept;
    static const AVFrame* frame(const MediaBufferRef& buffer) noexcept;
    static std::optional<std::int64_t> videoIngressNs(const MediaBufferRef& buffer) noexcept;
    static const MediaVideoFrameReadiness* readiness(const MediaBufferRef& buffer) noexcept;
    static bool isFrame(const MediaBufferRef& buffer) noexcept;
    static std::optional<std::uint64_t> generation(const MediaBufferRef& buffer) noexcept;
    static std::shared_ptr<const MediaCanonicalLineage> canonicalLineage(
        const MediaBufferRef& buffer) noexcept;
    static std::shared_ptr<const MediaVideoDisplayLineage> displayLineage(
        const MediaBufferRef& buffer) noexcept;
    static const std::shared_ptr<MediaGraphPayloadCreditLease>& payloadCredit(
        const MediaBufferRef& buffer) noexcept;
};

} // namespace media::ffmpeg::graph
