#pragma once

#include "internal/graph/model/MediaGraphTypes.h"
#include "internal/graph/protocol/rtp/MediaRtpPacketParser.h"
#include "internal/graph/protocol/rtp/MediaRtpVideoSignalingFacts.h"
#include "media_transcode/Result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace media::ffmpeg::graph {

struct MediaRtpVideoCadenceProgress final {
    std::optional<std::uint32_t> maximumReorderedPictures;
    std::size_t retainedTimestamps;
    std::size_t presentationTimestamps;
    std::size_t requiredPresentationTimestamps;
};

class MediaRtpVideoFrameRateObserver final {
public:
    static ::media::Result<MediaRtpVideoFrameRateObserver> create(
        int clockRate);
    ::media::Status bind(const MediaRtpVideoSignalingFacts& signaling);

    ::media::Status observe(const MediaRtpPacket& packet);
    void discontinuity() noexcept;
    std::optional<MediaRational> frameRate() const noexcept;
    MediaRtpVideoCadenceProgress progress() const noexcept;

private:
    explicit MediaRtpVideoFrameRateObserver(int clockRate) noexcept;
    ::media::Status observePresentationTimestamp(std::int64_t timestamp);
    static constexpr std::size_t MaximumReorderedPictures = 32;
    static constexpr std::size_t RequiredPresentationTimestamps = 4;

    int m_clockRate = 0;
    std::optional<std::uint32_t> m_ssrc;
    std::optional<std::uint32_t> m_maximumReorderedPictures;
    // Before SPS binding retain the FIRST continuous prefix, never a sliding
    // cut through a reorder window. Codec maximum + existing sample size is
    // sufficient for any supported bound. Binding reuses this storage.
    std::array<std::int64_t, MaximumReorderedPictures + RequiredPresentationTimestamps> m_pendingPresentation{};
    std::size_t m_pendingCount = 0;
    std::optional<std::uint32_t> m_previousTimestamp;
    std::int64_t m_unwrappedTimestamp = 0;
    std::optional<std::int64_t> m_lastPresentation;
    // Three intervals are the smallest median sample that rejects one outlier.
    std::array<std::int64_t, RequiredPresentationTimestamps> m_frameTimestamps{};
    std::size_t m_frameCount = 0;
    std::optional<MediaRational> m_frameRate;
};

} // namespace media::ffmpeg::graph
