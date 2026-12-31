#pragma once

#include "internal/graph/time/MediaRunningTime.h"
#include "internal/graph/time/MediaTimestampUnwrapper.h"
#include "media_transcode/Result.h"

#include <cstdint>
#include <optional>
#include <variant>

namespace media::ffmpeg::graph {

struct MediaTsVideoOnlyProgramClockPolicy final {
    MediaTsVideoOnlyProgramClockPolicy() = delete;
    MediaTsVideoOnlyProgramClockPolicy(
        std::uint16_t selectedProgramNumber,
        std::uint16_t selectedPmtPid,
        std::uint16_t selectedPcrPid,
        std::uint16_t selectedVideoPid,
        std::int64_t selectedMaximumGap27Mhz) noexcept
        : programNumber(selectedProgramNumber),
          pmtPid(selectedPmtPid),
          pcrPid(selectedPcrPid),
          videoPid(selectedVideoPid),
          maximumGap27Mhz(selectedMaximumGap27Mhz)
    {
    }

    std::uint16_t programNumber;
    std::uint16_t pmtPid;
    std::uint16_t pcrPid;
    std::uint16_t videoPid;
    std::int64_t maximumGap27Mhz;
    bool operator==(const MediaTsVideoOnlyProgramClockPolicy&) const = default;
};

struct MediaTsAudioVideoProgramClockPolicy final {
    MediaTsAudioVideoProgramClockPolicy() = delete;
    MediaTsAudioVideoProgramClockPolicy(
        std::uint16_t selectedProgramNumber,
        std::uint16_t selectedPmtPid,
        std::uint16_t selectedPcrPid,
        std::uint16_t selectedVideoPid,
        std::uint16_t selectedAudioPid,
        std::int64_t selectedMaximumGap27Mhz) noexcept
        : programNumber(selectedProgramNumber),
          pmtPid(selectedPmtPid),
          pcrPid(selectedPcrPid),
          videoPid(selectedVideoPid),
          audioPid(selectedAudioPid),
          maximumGap27Mhz(selectedMaximumGap27Mhz)
    {
    }

    std::uint16_t programNumber;
    std::uint16_t pmtPid;
    std::uint16_t pcrPid;
    std::uint16_t videoPid;
    std::uint16_t audioPid;
    std::int64_t maximumGap27Mhz;
    bool operator==(const MediaTsAudioVideoProgramClockPolicy&) const = default;
};

using MediaTsProgramClockPolicy = std::variant<
    MediaTsVideoOnlyProgramClockPolicy,
    MediaTsAudioVideoProgramClockPolicy>;

struct MediaTsPcrObservation final {
    std::uint64_t byteOffset = 0;
    std::uint16_t pcrPid = 0;
    std::uint64_t pcr27Mhz = 0;
    bool discontinuity = false;
};

struct MediaTsPcrCalibration final {
    std::uint64_t generation = 0;
    std::int64_t pcr27Mhz = 0;
    MediaRunningTime sourceTime = MediaRunningTime::fromNanoseconds(0);
};

class MediaTsProgramClockTracker final {
public:
    static ::media::Result<MediaTsProgramClockTracker> create(
        MediaTsProgramClockPolicy policy,
        std::uint64_t generation);

    ::media::Status observe(const MediaTsPcrObservation& observation);
    ::media::Status observePcrContinuityLoss(std::uint16_t pid, std::uint64_t byteOffset);
    bool ready() const noexcept { return m_ready; }
    std::optional<std::uint64_t> lastResetOffset() const noexcept { return m_lastResetOffset; }
    std::uint64_t generation() const noexcept { return m_generation; }
    ::media::Result<MediaTsPcrCalibration> calibration() const;

private:
    MediaTsProgramClockTracker(MediaTsProgramClockPolicy policy,
                               std::uint64_t generation,
                               MediaTimestampUnwrapper unwrapper) noexcept;
    ::media::Status observeCandidate(const MediaTsPcrObservation& observation);
    ::media::Status reacquire(std::uint64_t byteOffset);

    MediaTsProgramClockPolicy m_policy;
    std::uint64_t m_generation;
    std::optional<std::uint64_t> m_lastResetOffset;
    MediaTimestampUnwrapper m_unwrapper;
    std::optional<std::int64_t> m_previousPcr;
    std::optional<std::uint64_t> m_previousByteOffset;
    std::optional<std::int64_t> m_generationPcrAnchor;
    std::optional<MediaRunningTime> m_generationSourceAnchor;
    std::optional<MediaRunningTime> m_lastPublishedSourceTime;
    std::optional<MediaTsPcrCalibration> m_calibration;
    bool m_ready = false;
    bool m_reacquiring = false;
};

} // namespace media::ffmpeg::graph
