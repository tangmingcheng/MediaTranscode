#pragma once

#include "internal/graph/protocol/rtp/depacketizer/MediaRtpVideoDepacketizer.h"

namespace media::ffmpeg::graph {

class MediaHevcRtpPicture final {
public:
    static constexpr std::size_t headerBytes = 2;
    static constexpr std::string_view incompleteMarker = "HEVC marker closed an incomplete access unit";

    std::optional<MediaRtpVideoDamage> observe(std::span<const std::uint8_t> bytes) noexcept;
    MediaRtpVideoPicture finish() noexcept;

private:
    enum class Access { AwaitingIrap, SkipRasl, Continuous };
    Access m_access = Access::AwaitingIrap;
    std::optional<std::uint8_t> m_firstSliceType;
};

using MediaHevcRtpDepacketizer =
    MediaRtpVideoDepacketizer<MediaHevcRtpNalUnitParser, MediaHevcRtpPicture>;

} // namespace media::ffmpeg::graph
