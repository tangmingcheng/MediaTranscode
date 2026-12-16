#pragma once

#include "internal/graph/planner/realtime/MediaWireTrafficEnvelope.h"
#include "internal/graph/time/MediaRunningTime.h"
#include "media_transcode/Result.h"

#include <cstdint>

namespace media::ffmpeg::graph {

class MediaDatagramPacingRatePlanner final {
public:
    static ::media::Result<std::uint64_t> baselineWireBytesPerSecond(
        const MediaWireTrafficEnvelope& wire);

    static ::media::Result<std::uint64_t> requiredWireBytesPerSecond(
        const MediaWireTrafficEnvelope& wire,
        MediaRunningTime maximumResidence);

    static ::media::Result<std::uint64_t> serviceBudgetAfterHandoffs(
        std::uint64_t budgetNs, std::uint64_t handoffs, MediaRunningTime releaseJitter);

    static ::media::Result<std::uint64_t> drainRateForWireBytes(
        std::uint64_t wireBytes, std::uint64_t datagrams,
        std::uint64_t budgetNs, std::uint64_t peakRate);

    MediaDatagramPacingRatePlanner() = delete;
};

} // namespace media::ffmpeg::graph
