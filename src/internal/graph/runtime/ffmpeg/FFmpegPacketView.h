#pragma once

#include "internal/graph/model/MediaVideoDecodeLineageProduct.h"
#include "internal/graph/runtime/buffer/FFmpegPacketBuffer.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "media_transcode/Result.h"

namespace media::ffmpeg::graph {

struct MediaCanonicalLineage;
struct MediaVideoIngressLineage;

class FFmpegPacketView final {
public:
    static FFmpegPacketBuffer* packetBuffer(const MediaBufferRef& buffer) noexcept;
    static AVPacket* writablePacket(const MediaBufferRef& buffer) noexcept;
    static const AVPacket* packet(const MediaBufferRef& buffer) noexcept;
    static const AVPacket* muxPacket(const MediaBufferRef& buffer) noexcept;
    static bool isPacket(const MediaBufferRef& buffer) noexcept;
    static ::media::Result<MediaVideoIngressLineage> videoPacketLineage(
        const MediaBufferRef& buffer, MediaVideoDecodeLineageProduct product);
    static std::shared_ptr<const MediaCanonicalLineage> canonicalLineage(
        const MediaBufferRef& buffer) noexcept;
    static const std::shared_ptr<MediaGraphPayloadCreditLease>& payloadCredit(
        const MediaBufferRef& buffer) noexcept;
};

} // namespace media::ffmpeg::graph
