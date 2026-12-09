#include "internal/graph/protocol/mpegts/MediaTsPacketDurationEvidence.h"

#include <limits>
#include <numeric>

namespace media::ffmpeg::graph {

::media::Result<MediaRational> MediaTsPacketDurationEvidence::packetRate() const
{
    if (packetDuration <= 0 ||
        timeBase.num <= 0 || timeBase.den <= 0 ||
        packetDuration >
            (std::numeric_limits<std::int64_t>::max)() /
                timeBase.num) {
        return ::media::Result<MediaRational>::failure(
            ::media::ErrorInfo::notInitialized(
                "MPEG-TS packet rate requires positive packet-duration evidence"));
    }
    const std::int64_t numerator = timeBase.den;
    const std::int64_t denominator =
        packetDuration * timeBase.num;
    const std::int64_t divisor = std::gcd(numerator, denominator);
    const std::int64_t reducedNumerator = numerator / divisor;
    const std::int64_t reducedDenominator = denominator / divisor;
    if (reducedNumerator <= 0 || reducedDenominator <= 0 ||
        reducedNumerator > (std::numeric_limits<int>::max)() ||
        reducedDenominator > (std::numeric_limits<int>::max)()) {
        return ::media::Result<MediaRational>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MPEG-TS packet-duration frame rate exceeds planner range"));
    }
    return ::media::Result<MediaRational>::success(MediaRational{
        static_cast<int>(reducedNumerator),
        static_cast<int>(reducedDenominator)});
}

} // namespace media::ffmpeg::graph
