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

class MediaRtpVideoFrameRateObserver final {
public:
    static ::media::Result<MediaRtpVideoFrameRateObserver> create(
        int clockRate, const MediaRtpVideoSignalingFacts& signaling);

    ::media::Status observe(const MediaRtpPacket& packet);
    void discontinuity() noexcept;
    std::optional<MediaRational> frameRate() const noexcept;

private:
    MediaRtpVideoFrameRateObserver(int clockRate, std::uint32_t maximumReorderedPictures) noexcept;

    int m_clockRate = 0;
    std::optional<std::uint32_t> m_ssrc;
    std::uint32_t m_maximumReorderedPictures = 0;
    // H.264: at most 16 frame buffers / 32 field access units. HEVC's
    // supported SPS bound is smaller. One extra item releases the earliest.
    std::array<std::int64_t, 33> m_pendingPresentation{};
    std::size_t m_pendingCount = 0;
    std::optional<std::uint32_t> m_previousTimestamp;
    std::int64_t m_unwrappedTimestamp = 0;
    std::optional<std::int64_t> m_lastPresentation;
    // Three intervals are the smallest median sample that rejects one outlier.
    std::array<std::int64_t, 4> m_frameTimestamps{};
    std::size_t m_frameCount = 0;
    std::optional<MediaRational> m_frameRate;
};

} // namespace media::ffmpeg::graph
