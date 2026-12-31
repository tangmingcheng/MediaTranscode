#include "internal/graph/protocol/rtp/depacketizer/MediaH264RtpDepacketizer.h"

namespace media::ffmpeg::graph {

std::optional<MediaRtpVideoDamage> MediaH264RtpPicture::observe(
    std::span<const std::uint8_t> bytes) noexcept
{
    const auto type = bytes[0] & 0x1f;
    if (type >= 1 && type <= 5 && bytes.size() == headerBytes)
        return MediaRtpVideoDamage{"H264 RTP slice has no slice header", std::nullopt};
    if (type < 1 || type > 5) return std::nullopt;
    if (m_idr && *m_idr != (type == 5))
        return MediaRtpVideoDamage{"H264 RTP access unit contains IDR and non-IDR slices", std::nullopt};
    if (type == 5 && !m_idr) {
        // first_mb_in_slice is the first unsigned Exp-Golomb value. An
        // intervening P picture cannot prove the next IDR has its first slice.
        if (m_verifyIdrStart && !(bytes[headerBytes] & 0x80))
            return MediaRtpVideoDamage{"H264 RTP IDR has no initial slice", std::nullopt};
    }
    m_idr = type == 5;
    return std::nullopt;
}

MediaRtpVideoPicture MediaH264RtpPicture::finish() noexcept
{
    const bool idr = m_idr && *m_idr;
    m_idr.reset();
    if (!idr) return MediaRtpVideoPicture::Dependent;
    m_verifyIdrStart = false;
    return MediaRtpVideoPicture::RandomAccess;
}

} // namespace media::ffmpeg::graph
