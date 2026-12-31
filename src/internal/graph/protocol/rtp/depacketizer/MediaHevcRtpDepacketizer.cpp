#include "internal/graph/protocol/rtp/depacketizer/MediaHevcRtpDepacketizer.h"

namespace media::ffmpeg::graph {

std::optional<MediaRtpVideoDamage> MediaHevcRtpPicture::observe(
    std::span<const std::uint8_t> bytes) noexcept
{
    const auto type = static_cast<std::uint8_t>((bytes[0] >> 1) & 0x3f);
    if (type >= 32) return std::nullopt;
    if (bytes.size() == headerBytes)
        return MediaRtpVideoDamage{"HEVC RTP slice has no segment header", std::nullopt};
    const bool first = (bytes[headerBytes] & 0x80) != 0;
    if (!m_firstSliceType && !first)
        return MediaRtpVideoDamage{"HEVC RTP picture has no first slice segment", std::nullopt};
    if (m_firstSliceType && (first || *m_firstSliceType != type))
        return MediaRtpVideoDamage{"HEVC RTP access unit contains conflicting slices", std::nullopt};
    m_firstSliceType = type;
    return std::nullopt;
}

MediaRtpVideoPicture MediaHevcRtpPicture::finish() noexcept
{
    if (!m_firstSliceType) return MediaRtpVideoPicture::Dependent;
    const auto type = *m_firstSliceType;
    m_firstSliceType.reset();
    if (type >= 16 && type <= 21) {
        m_access = m_access == Access::AwaitingIrap ? Access::SkipRasl : Access::Continuous;
        return MediaRtpVideoPicture::RandomAccess;
    }
    // RFC 7798 section 1.1.2. An IRAP at random access cannot supply
    // references from before the boundary. RADL pictures remain decodable.
    if (type == 8 || type == 9)
        return m_access == Access::SkipRasl
            ? MediaRtpVideoPicture::DiscardLeading : MediaRtpVideoPicture::Rasl;
    if (m_access == Access::SkipRasl && type != 6 && type != 7) m_access = Access::Continuous;
    return MediaRtpVideoPicture::Dependent;
}

} // namespace media::ffmpeg::graph
