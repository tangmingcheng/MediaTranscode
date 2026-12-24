#pragma once

#include "internal/graph/protocol/rtp/MediaRtpDepacketizer.h"
#include "internal/graph/protocol/rtp/MediaRtpAccessUnitContinuity.h"
#include "internal/graph/protocol/rtp/MediaRtpNalUnitParser.h"

#include <optional>

namespace media::ffmpeg::graph {

class MediaHevcRtpDepacketizer final : public MediaRtpDepacketizer {
public:
    MediaHevcRtpDepacketizer(MediaRtpDepacketizerConfig config,
                               std::size_t maximumAccessUnitBytes, MediaLineageAllocationScope allocation);
    ::media::Result<MediaRtpDepacketizerResult> push(const MediaRtpPacket& packet) override;
    void discontinuity(MediaRtpDiscontinuityReason reason) noexcept override;
    MediaRtpAssemblyState assemblyState() const noexcept override
    {
        return !m_accessUnit.empty() || m_timestamp || m_nalParser.hasIncompleteFragment()
            ? MediaRtpAssemblyState::Incomplete : MediaRtpAssemblyState::Empty;
    }

private:
    void discardAssembly(std::optional<std::uint32_t> damagedTimestamp) noexcept;
    ::media::Result<MediaRtpDepacketizerResult> pushValidated(const MediaRtpPacket& packet);
    ::media::Result<MediaRtpDepacketizerResult> finish(const MediaRtpPacket& packet);
    MediaRtpDepacketizerConfig m_config;
    std::size_t m_maximumAccessUnitBytes;
    MediaRtpAccessUnitContinuity m_continuity;
    MediaHevcRtpNalUnitParser m_nalParser;
    std::vector<uint8_t> m_accessUnit;
    std::optional<uint32_t> m_timestamp;
    std::optional<std::uint8_t> m_firstSliceType;
};

} // namespace media::ffmpeg::graph
