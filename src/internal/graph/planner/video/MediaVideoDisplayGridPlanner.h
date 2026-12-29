#pragma once

#include "internal/graph/model/MediaVideoDisplayGridPlan.h"
#include "internal/graph/model/MediaGraphTypes.h"
#include "media_transcode/Result.h"

extern "C" {
#include <libavutil/mathematics.h>
}

#include <cstdint>
#include <limits>
#include <utility>

namespace media::ffmpeg::graph {

inline ::media::Result<MediaVideoDisplayGridPlan> planMediaVideoDisplayGrid(
    std::string outputIdentity, int clockRate, MediaRational maximumGap, MediaRational targetRate)
{
    using Result = ::media::Result<MediaVideoDisplayGridPlan>;
    if (outputIdentity.empty() || clockRate <= 0 || maximumGap.num <= 0 || maximumGap.den <= 0 ||
        targetRate.num <= 0 || targetRate.den <= 0 ||
        static_cast<std::int64_t>(clockRate) * targetRate.den < targetRate.num)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video display grid requires an output identity and distinct representable output ticks"));

    // Adjacent rounded grid indices differ by at most ceil(delta / period).
    // The converter skips the gap instead of staging ticks beyond this limit.
    const AVRational timeBase{1, clockRate};
    const auto gapTicks = av_rescale_q_rnd(1, {maximumGap.num, maximumGap.den}, timeBase, AV_ROUND_UP);
    if (gapTicks <= 0) return Result::failure(::media::ErrorInfo::invalidArgument(
        "Video duplication gap cannot be represented in the source time base"));
    const auto pending = av_rescale_q_rnd(gapTicks, timeBase, {targetRate.den, targetRate.num}, AV_ROUND_UP);
    if (pending <= 0 || pending > (std::numeric_limits<int>::max)())
        return Result::failure(::media::ErrorInfo::invalidArgument("Video display grid pending bound overflows"));
    return Result::success({std::move(outputIdentity), clockRate, static_cast<std::size_t>(pending)});
}

} // namespace media::ffmpeg::graph
