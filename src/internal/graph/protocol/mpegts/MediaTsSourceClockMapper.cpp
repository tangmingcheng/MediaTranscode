#include "internal/graph/protocol/mpegts/MediaTsSourceClockMapper.h"

extern "C" {
#include <libavutil/mathematics.h>
}
#include <limits>

namespace media::ffmpeg::graph {

namespace {

constexpr std::int64_t ptsModulus = std::int64_t{1} << 33;

::media::Result<std::int64_t> checkedAdd(std::int64_t lhs, std::int64_t rhs)
{
    if ((rhs > 0 && lhs > std::numeric_limits<std::int64_t>::max() - rhs) ||
        (rhs < 0 && lhs < std::numeric_limits<std::int64_t>::min() - rhs)) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS extended timestamp overflow"));
    }
    return ::media::Result<std::int64_t>::success(lhs + rhs);
}

::media::Result<std::int64_t> alignToNearestEpoch(std::uint64_t raw, std::int64_t anchor)
{
    const auto delta = av_compare_mod(raw, static_cast<std::uint64_t>(anchor), ptsModulus);
    if (delta == ptsModulus / 2 || delta == -ptsModulus / 2)
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument("Ambiguous MPEG-TS timestamp epoch"));
    return checkedAdd(anchor, delta);
}

::media::Result<std::int64_t> checkedSubtract(std::int64_t lhs, std::int64_t rhs)
{
    if ((rhs > 0 && lhs < std::numeric_limits<std::int64_t>::min() + rhs) ||
        (rhs < 0 && lhs > std::numeric_limits<std::int64_t>::max() + rhs)) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS source delta overflow"));
    }
    return ::media::Result<std::int64_t>::success(lhs - rhs);
}

} // namespace

MediaTsSourceClockMapper::MediaTsSourceClockMapper(
    MediaTsPcrCalibration calibration,
    MediaTimestampUnwrapper dtsUnwrapper) noexcept
    : m_calibration(calibration)
    , m_epochAnchor(calibration.pcr27Mhz / 300)
    , m_dtsUnwrapper(std::move(dtsUnwrapper))
{
}

::media::Result<MediaTsSourceClockMapper> MediaTsSourceClockMapper::create(
    std::optional<MediaTsPcrCalibration> calibration)
{
    if (!calibration || calibration->pcr27Mhz < 0) {
        return ::media::Result<MediaTsSourceClockMapper>::failure(
            ::media::ErrorInfo::notInitialized("Locked non-negative PCR evidence is required for source mapping"));
    }
    auto dts = MediaTimestampUnwrapper::create(
        MediaTimestampCounterKind::MpegTsPtsDts33, calibration->generation);
    if (!dts) return ::media::Result<MediaTsSourceClockMapper>::failure(dts.error());
    return ::media::Result<MediaTsSourceClockMapper>::success(
        MediaTsSourceClockMapper(*calibration, std::move(dts.value())));
}

::media::Result<MediaTsMappedSourceTiming> MediaTsSourceClockMapper::map(
    std::optional<std::uint64_t> pts33,
    std::optional<std::uint64_t> dts33)
{
    using Result = ::media::Result<MediaTsMappedSourceTiming>;
    MediaTsMappedSourceTiming result{std::nullopt, std::nullopt, m_calibration.generation};
    if (!pts33 && !dts33) return Result::success(result);
    if ((pts33 && *pts33 >= ptsModulus) || (dts33 && *dts33 >= ptsModulus))
        return Result::failure(::media::ErrorInfo::invalidArgument("MPEG-TS PTS/DTS is outside 33-bit range"));

    MediaTsSourceClockMapper candidate = *this;
    if (dts33) {
        auto anchor = candidate.extendDecodeClock(*dts33);
        if (!anchor) return Result::failure(anchor.error());
        auto decode = sourceTime(anchor.value());
        if (!decode) return Result::failure(decode.error());
        candidate.m_epochAnchor = anchor.value();
        result.decodeTime = decode.value();
    }
    if (pts33) {
        // PTS may reorder. Without DTS it tracks only the epoch, never decode order.
        auto aligned = alignToNearestEpoch(*pts33, candidate.m_epochAnchor);
        if (!aligned) return Result::failure(aligned.error());
        if (dts33 && aligned.value() < candidate.m_epochAnchor)
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "MPEG-TS presentation precedes decode"));
        if (!dts33) candidate.m_epochAnchor = aligned.value();
        auto presentation = sourceTime(aligned.value());
        if (!presentation) return Result::failure(presentation.error());
        result.presentationTime = presentation.value();
    }
    *this = std::move(candidate);
    return Result::success(std::move(result));
}

::media::Result<std::int64_t> MediaTsSourceClockMapper::extendDecodeClock(std::uint64_t raw)
{
    auto timestamp = MediaProtocolTimestamp::create(static_cast<std::int64_t>(raw), 1, 90'000);
    if (!timestamp) return ::media::Result<std::int64_t>::failure(timestamp.error());
    auto unwrapped = m_dtsUnwrapper.unwrap(timestamp.value());
    if (unwrapped.status != MediaTimestampUnwrapStatus::Value || !unwrapped.timestamp) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS decode clock regression or unwrap failure"));
    }

    std::int64_t aligned = 0;
    if (!m_dtsEpochOffset) {
        auto initial = alignToNearestEpoch(raw, m_epochAnchor);
        if (!initial) {
            return ::media::Result<std::int64_t>::failure(initial.error());
        }
        aligned = initial.value();
        m_dtsEpochOffset = aligned - unwrapped.timestamp->ticks();
    } else {
        auto extended = checkedAdd(unwrapped.timestamp->ticks(), *m_dtsEpochOffset);
        if (!extended) {
            return ::media::Result<std::int64_t>::failure(extended.error());
        }
        aligned = extended.value();
    }
    return ::media::Result<std::int64_t>::success(aligned);
}

::media::Result<MediaRunningTime> MediaTsSourceClockMapper::sourceTime(std::int64_t aligned) const
{
    const std::int64_t pcrAnchor90Khz = m_calibration.pcr27Mhz / 300;
    auto deltaTicks = checkedSubtract(aligned, pcrAnchor90Khz);
    if (!deltaTicks) {
        return ::media::Result<MediaRunningTime>::failure(deltaTicks.error());
    }
    auto delta = MediaRunningTime::checkedFromTicks(
        deltaTicks.value(), 1, 90'000);
    if (!delta) return ::media::Result<MediaRunningTime>::failure(delta.error());
    return m_calibration.sourceTime.checkedAdd(delta.value());
}

} // namespace media::ffmpeg::graph
