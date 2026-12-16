#pragma once

#include "internal/graph/planner/realtime/MediaWireTrafficEnvelope.h"
#include "internal/graph/time/MediaRunningTime.h"
#include "media_transcode/Result.h"

#include <cstdint>

namespace media::ffmpeg::graph {

// Only the shared service curve may consume this credit. Local pacing,
// queue backpressure and socket readiness always use blocking waits.
class MediaDatagramScopeWaitBudget final {
public:
    explicit MediaDatagramScopeWaitBudget(MediaRunningTime peakSerialization) noexcept
        : m_remainingNs(peakSerialization.nanoseconds()) {}

    bool consume(std::int64_t remainingNs) noexcept
    {
        if (remainingNs <= 0 || remainingNs > m_remainingNs) return false;
        m_remainingNs -= remainingNs;
        return true;
    }

private:
    std::int64_t m_remainingNs;
};

class MediaDatagramPacingRatePlanner final {
public:
    static ::media::Result<std::uint64_t> baselineWireBytesPerSecond(
        const MediaWireTrafficEnvelope& wire);

    static ::media::Result<std::uint64_t> requiredWireBytesPerSecond(
        const MediaWireTrafficEnvelope& wire,
        MediaRunningTime maximumResidence);

    static ::media::Result<std::uint64_t> drainRateForWireBytes(
        std::uint64_t wireBytes, std::uint64_t datagrams,
        std::uint64_t budgetNs, std::uint64_t peakRate);

    MediaDatagramPacingRatePlanner() = delete;
};

} // namespace media::ffmpeg::graph
