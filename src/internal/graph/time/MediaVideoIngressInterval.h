#pragma once

#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <limits>

namespace media::ffmpeg::graph {

// Forward receiver time separates independently timestamped video generations.
inline ::media::Result<std::int64_t> mediaVideoIngressInterval(
    std::int64_t previousNs, std::int64_t receivedNs, int clockRate)
{
    using Result = ::media::Result<std::int64_t>;
    if (previousNs <= 0 || receivedNs <= previousNs || clockRate <= 0)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video generation has no forward ingress interval"));
    auto ticks = MediaCheckedArithmetic::ceilScale(
        static_cast<std::uint64_t>(receivedNs - previousNs),
        clockRate, 1'000'000'000, "Video receiver interval");
    if (!ticks) return Result::failure(ticks.error());
    if (ticks.value() > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video receiver interval exceeds packet timestamp range"));
    return Result::success(static_cast<std::int64_t>(ticks.value()));
}

} // namespace media::ffmpeg::graph
