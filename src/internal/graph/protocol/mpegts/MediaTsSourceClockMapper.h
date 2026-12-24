#pragma once

#include "internal/graph/protocol/mpegts/MediaTsProgramClockTracker.h"

#include <optional>

namespace media::ffmpeg::graph {

struct MediaTsMappedSourceTiming final {
    std::optional<MediaRunningTime> presentationTime;
    std::optional<MediaRunningTime> decodeTime;
    std::uint64_t generation = 0;
};

class MediaTsSourceClockMapper final {
public:
    static ::media::Result<MediaTsSourceClockMapper> create(
        std::optional<MediaTsPcrCalibration> calibration);

    ::media::Result<MediaTsMappedSourceTiming> map(
        std::optional<std::uint64_t> pts33,
        std::optional<std::uint64_t> dts33);

private:
    MediaTsSourceClockMapper(MediaTsPcrCalibration calibration,
                             MediaTimestampUnwrapper dtsUnwrapper) noexcept;
    ::media::Result<std::int64_t> extendDecodeClock(std::uint64_t raw);
    ::media::Result<MediaRunningTime> sourceTime(std::int64_t aligned) const;

    MediaTsPcrCalibration m_calibration;
    std::int64_t m_epochAnchor;
    MediaTimestampUnwrapper m_dtsUnwrapper;
    std::optional<std::int64_t> m_dtsEpochOffset;
};

} // namespace media::ffmpeg::graph
