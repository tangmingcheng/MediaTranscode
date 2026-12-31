#pragma once

#include "internal/graph/protocol/rtp/MediaRtpUdpChannel.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace media::ffmpeg::graph {

struct MediaRtpIngressBatchEntry final {
    MediaRtpUdpChannel channel;
    std::span<const std::byte> bytes;
    std::int64_t observedAtNanoseconds;
};

struct MediaRtpIngressStorageState;

class MediaRtpIngressBatch final {
public:
    MediaRtpIngressBatch() = delete;
    ~MediaRtpIngressBatch();

    MediaRtpIngressBatch(const MediaRtpIngressBatch&) = delete;
    MediaRtpIngressBatch& operator=(const MediaRtpIngressBatch&) = delete;
    MediaRtpIngressBatch(MediaRtpIngressBatch&& other) noexcept;
    MediaRtpIngressBatch& operator=(MediaRtpIngressBatch&& other) noexcept;

    std::span<const MediaRtpIngressBatchEntry> entries() const noexcept;
    // Split only at an interior boundary. Both views pin the original
    // arena until the last lease returns, with no payload copies.
    std::optional<MediaRtpIngressBatch> splitPrefix(std::size_t count) noexcept;
    void consumeFront() noexcept { m_entries = m_entries.subspan(1); }

private:
    // Each disjoint view has a single owner and may be moved.
    friend class MediaRtpIngressStorage;
    MediaRtpIngressBatch(
        std::shared_ptr<MediaRtpIngressStorageState> storage,
        std::span<const MediaRtpIngressBatchEntry> entries) noexcept;
    void release() noexcept;

    std::shared_ptr<MediaRtpIngressStorageState> m_storage;
    std::span<const MediaRtpIngressBatchEntry> m_entries;
};

} // namespace media::ffmpeg::graph
