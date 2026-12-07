#include "internal/graph/protocol/rtp/MediaRtpPacketTimestampAligner.h"

#include <limits>

namespace media::ffmpeg::graph {

::media::Result<std::int64_t> MediaRtpPacketTimestampAligner::signedDistance(
    std::uint32_t timestamp, std::uint32_t anchor)
{
    constexpr std::uint32_t HalfRange = 0x80000000U;
    constexpr std::int64_t FullRange = 0x100000000LL;
    const std::uint32_t delta = timestamp - anchor;
    if (delta == HalfRange)
        return ::media::Result<std::int64_t>::failure(::media::ErrorInfo::invalidArgument(
            "RTP packet timestamp is half-range ambiguous"));
    return ::media::Result<std::int64_t>::success(delta < HalfRange
        ? static_cast<std::int64_t>(delta) : static_cast<std::int64_t>(delta) - FullRange);
}

::media::Result<std::uint64_t> MediaRtpPacketTimestampAligner::align(
    const MediaRtpSourceClockCalibration& calibration,
    std::uint32_t rawRtpTimestamp) const
{
    if (calibration.confidence != MediaRtpSourceClockConfidence::Locked ||
        calibration.extendedRtpAnchor < 0 ||
        static_cast<std::uint32_t>(calibration.extendedRtpAnchor) !=
            calibration.rtpAnchor) {
        return ::media::Result<std::uint64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "RTP packet timestamp alignment requires a coherent locked anchor"));
    }
    auto delta = signedDistance(rawRtpTimestamp, calibration.rtpAnchor);
    if (!delta) return ::media::Result<std::uint64_t>::failure(delta.error());
    const auto signedDelta = delta.value();
    if ((signedDelta > 0 && calibration.extendedRtpAnchor >
                               std::numeric_limits<std::int64_t>::max() - signedDelta) ||
        (signedDelta < 0 && calibration.extendedRtpAnchor < -signedDelta)) {
        return ::media::Result<std::uint64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "RTP packet timestamp alignment overflows the locked cycle"));
    }
    return ::media::Result<std::uint64_t>::success(
        static_cast<std::uint64_t>(calibration.extendedRtpAnchor + signedDelta));
}

} // namespace media::ffmpeg::graph
