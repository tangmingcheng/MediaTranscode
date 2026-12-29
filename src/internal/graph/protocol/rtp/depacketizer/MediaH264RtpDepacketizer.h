#pragma once

#include "internal/graph/protocol/rtp/depacketizer/MediaRtpVideoDepacketizer.h"

namespace media::ffmpeg::graph {

class MediaH264RtpPicture final {
public:
    static constexpr std::size_t headerBytes = 1;
    static constexpr std::string_view incompleteMarker = "H264 marker closed an incomplete access unit";

    std::optional<MediaRtpVideoDamage> observe(std::span<const std::uint8_t> bytes) noexcept;
    MediaRtpVideoPicture finish() noexcept;

private:
    std::optional<bool> m_idr;
    bool m_verifyIdrStart = true;
};

using MediaH264RtpDepacketizer =
    MediaRtpVideoDepacketizer<MediaH264RtpNalUnitParser, MediaH264RtpPicture>;

} // namespace media::ffmpeg::graph
