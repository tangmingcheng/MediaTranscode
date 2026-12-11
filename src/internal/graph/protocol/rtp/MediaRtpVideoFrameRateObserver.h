#pragma once

#include "internal/graph/model/MediaGraphTypes.h"
#include "internal/graph/protocol/rtp/MediaRtpPacketParser.h"
#include "media_transcode/Result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace media::ffmpeg::graph {

class MediaRtpVideoFrameRateObserver final {
public:
    static ::media::Result<MediaRtpVideoFrameRateObserver> create(
        int clockRate);

    ::media::Status observe(const MediaRtpPacket& packet);
    void discontinuity() noexcept;
    std::optional<MediaRational> frameRate() const noexcept;

private:
    explicit MediaRtpVideoFrameRateObserver(int clockRate) noexcept;

    int m_clockRate = 0;
    std::optional<std::uint32_t> m_ssrc;
    // Three intervals are the smallest median sample that rejects one outlier.
    std::array<std::uint32_t, 4> m_frameTimestamps{};
    std::size_t m_frameCount = 0;
    std::optional<MediaRational> m_frameRate;
};

} // namespace media::ffmpeg::graph
