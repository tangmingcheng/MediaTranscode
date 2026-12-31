#pragma once

#include "internal/graph/model/MediaStreamKind.h"
#include "internal/graph/model/MediaGraphTypes.h"
#include "internal/graph/protocol/rtp/MediaRtpPacketParser.h"
#include "internal/graph/protocol/rtp/MediaRtpAccessUnitContinuity.h"
#include "internal/graph/protocol/rtp/MediaRtpVideoDamage.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "media_transcode/Result.h"
#include "internal/graph/runtime/storage/MediaLineageVector.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace media::ffmpeg::graph {

struct MediaRtpDepacketizerConfig final {
    MediaStreamKind streamKind = MediaStreamKind::Unknown;
    std::string codecName;
    std::string fmtp;
    uint8_t payloadType = 0;
    int clockRate = 0;
    int channels = 0;
    int accessUnitDurationRtpTicks = 0;
    std::optional<bool> waitForKeyFrameAfterLoss;
};

struct MediaRtpAccessUnit final {
    ::media::ffmpeg::PacketPtr packet;
    uint32_t rtpTimestamp = 0;
    MediaRational timeBase;
    bool rasl = false;
};

struct MediaRtpDepacketizerResult final {
    explicit MediaRtpDepacketizerResult(MediaLineageAllocationScope allocation)
        : accessUnits(MediaLineageAllocator<MediaRtpAccessUnit>{std::move(allocation)}) {}
    MediaLineageVector<MediaRtpAccessUnit> accessUnits;
    // A new packet can both prove loss of the prior marker and start a
    // complete random-access picture. Never discard that second observation.
    std::optional<std::uint32_t> abandonedTimestamp;
    std::optional<MediaRtpVideoDamage> damage;
    bool skippedLeadingPicture = false;

    bool hasVideoLoss() const noexcept { return damage || abandonedTimestamp; }
};

enum class MediaRtpAssemblyState { Empty, Incomplete };

class MediaRtpDepacketizer {
public:
    virtual ~MediaRtpDepacketizer() = default;
    virtual ::media::Result<MediaRtpDepacketizerResult> push(const MediaRtpPacket& packet) = 0;
    virtual void discontinuity(MediaRtpAssemblyReset cause) noexcept = 0;
    virtual MediaRtpAssemblyState assemblyState() const noexcept = 0;
    bool suppressesTimestamp(std::uint32_t timestamp) const noexcept
    { return m_continuity.suppresses(timestamp); }
protected:
    explicit MediaRtpDepacketizer(MediaLineageAllocationScope allocation)
        : m_allocation(std::move(allocation)) {}
    const MediaLineageAllocationScope& allocation() const noexcept { return m_allocation; }
    MediaRtpAccessUnitContinuity m_continuity;
private:
    MediaLineageAllocationScope m_allocation;
};

::media::Result<std::size_t> rtpAccessUnitNalCapacity(
    std::size_t assembledBytes, std::size_t maximumAccessUnitBytes);
::media::Status appendRtpAccessUnitNal(
    std::vector<std::uint8_t>& output, std::span<const std::uint8_t> nal,
    std::size_t maximumAccessUnitBytes);

::media::Result<MediaRtpAccessUnit> makeRtpAccessUnit(std::vector<uint8_t> bytes,
                                                      uint32_t rtpTimestamp,
                                                      int clockRate,
                                                      int64_t duration,
                                                      bool keyFrame);

} // namespace media::ffmpeg::graph
