#pragma once

#include "media_transcode/Result.h"
#include <cstdint>
#include <optional>

namespace media::ffmpeg::graph {

// Receiver-owned output timeline for a raw RTP video route with no clock binder.
class MediaRtpVideoIngressTimeline final {
public:
    explicit MediaRtpVideoIngressTimeline(int clockRate) noexcept : m_clockRate(clockRate) {}
    void startSegment(std::uint64_t generation, std::int64_t frameTicks) noexcept;
    ::media::Result<std::int64_t> observe(std::uint64_t generation, std::uint32_t timestamp,
                                          std::int64_t receivedAtNs);
private:
    struct Point {
        std::uint64_t generation;
        std::uint32_t timestamp;
        std::int64_t presentationTicks;
        std::int64_t presentationHighWater;
        std::int64_t receivedAtNs;
    };
    int m_clockRate;
    std::optional<Point> m_last;
    struct SegmentStart {
        std::uint64_t generation;
        std::int64_t frameTicks;
    };
    std::optional<SegmentStart> m_segmentStart;
};

} // namespace media::ffmpeg::graph
