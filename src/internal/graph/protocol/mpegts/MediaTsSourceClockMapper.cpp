#include "internal/graph/protocol/mpegts/MediaTsSourceClockMapper.h"

#include <algorithm>
#include <array>
#include <limits>

namespace media::ffmpeg::graph {

namespace {

constexpr std::int64_t ptsModulus = std::int64_t{1} << 33;

std::uint64_t distance(std::int64_t lhs, std::int64_t rhs) noexcept
{
    const auto magnitude = [](std::int64_t value) noexcept {
        return value >= 0
            ? static_cast<std::uint64_t>(value)
            : static_cast<std::uint64_t>(-(value + 1)) + 1;
    };
    if ((lhs < 0) != (rhs < 0)) return magnitude(lhs) + magnitude(rhs);
    const std::uint64_t left = magnitude(lhs);
    const std::uint64_t right = magnitude(rhs);
    return left >= right ? left - right : right - left;
}

::media::Result<std::int64_t> alignToNearestEpoch(std::int64_t raw,
                                                  std::int64_t anchor)
{
    if (anchor < 0 || raw < 0 || raw >= ptsModulus) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS epoch alignment input is invalid"));
    }

    const std::int64_t anchorEpoch = anchor / ptsModulus;
    std::array<std::int64_t, 3> candidates{};
    std::size_t count = 0;
    auto appendCandidate = [&](std::int64_t epoch) {
        if (epoch == -1) {
            candidates[count++] = raw - ptsModulus;
            return;
        }
        if (epoch < 0 || epoch >
            (std::numeric_limits<std::int64_t>::max() - raw) / ptsModulus) return;
        candidates[count++] = epoch * ptsModulus + raw;
    };
    appendCandidate(anchorEpoch - 1);
    appendCandidate(anchorEpoch);
    if (anchorEpoch < std::numeric_limits<std::int64_t>::max() / ptsModulus)
        appendCandidate(anchorEpoch + 1);
    if (count == 0) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS epoch has no representable candidate"));
    }

    std::int64_t selected = candidates[0];
    std::uint64_t selectedDistance = distance(selected, anchor);
    for (std::size_t index = 1; index < count; ++index) {
        const std::uint64_t candidateDistance = distance(candidates[index], anchor);
        if (candidateDistance < selectedDistance ||
            (candidateDistance == selectedDistance && candidates[index] < selected)) {
            selected = candidates[index];
            selectedDistance = candidateDistance;
        }
    }
    return ::media::Result<std::int64_t>::success(selected);
}

::media::Result<std::int64_t> checkedAdd(std::int64_t lhs, std::int64_t rhs)
{
    if ((rhs > 0 && lhs > std::numeric_limits<std::int64_t>::max() - rhs) ||
        (rhs < 0 && lhs < std::numeric_limits<std::int64_t>::min() - rhs)) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS extended timestamp overflow"));
    }
    return ::media::Result<std::int64_t>::success(lhs + rhs);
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

    // Decode order is monotonic. A PTS-only PES carries no separate decode timestamp.
    MediaTsSourceClockMapper candidate = *this;
    auto anchor = candidate.extendDecodeClock(dts33 ? *dts33 : *pts33);
    if (!anchor) return Result::failure(anchor.error());
    if (dts33) {
        auto decode = sourceTime(anchor.value());
        if (!decode) return Result::failure(decode.error());
        result.decodeTime = decode.value();
    }
    if (pts33) {
        const auto delay = dts33 ? (*pts33 + ptsModulus - *dts33) % ptsModulus : 0;
        if (delay >= ptsModulus / 2)
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "MPEG-TS presentation precedes decode or has ambiguous epoch"));
        auto aligned = checkedAdd(anchor.value(), static_cast<std::int64_t>(delay));
        if (!aligned) return Result::failure(aligned.error());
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

    const std::int64_t pcrAnchor90Khz = m_calibration.pcr27Mhz / 300;
    std::int64_t aligned = 0;
    if (!m_dtsEpochOffset) {
        auto initial = alignToNearestEpoch(unwrapped.timestamp->ticks(), pcrAnchor90Khz);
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
