#include "internal/graph/protocol/rtp/depacketizer/MediaH264RtpDepacketizer.h"

namespace media::ffmpeg::graph {

MediaH264RtpDepacketizer::MediaH264RtpDepacketizer(
    MediaRtpDepacketizerConfig config, std::size_t maximumAccessUnitBytes, MediaLineageAllocationScope allocation)
    : MediaRtpDepacketizer(std::move(allocation)), m_config(std::move(config)), m_maximumAccessUnitBytes(maximumAccessUnitBytes),
      m_nalParser(m_config.payloadType)
{
}

::media::Result<MediaRtpDepacketizerResult> MediaH264RtpDepacketizer::push(
    const MediaRtpPacket& packet)
{
    auto result = pushValidated(packet);
    if (!result) discontinuity(MediaRtpDiscontinuityReason::SequenceGap);
    return result;
}

::media::Result<MediaRtpDepacketizerResult>
MediaH264RtpDepacketizer::pushValidated(const MediaRtpPacket& packet)
{
    if (m_timestamp && *m_timestamp != packet.timestamp &&
        !m_accessUnit.empty()) {
        discontinuity(MediaRtpDiscontinuityReason::SequenceGap);
    }
    if (!m_continuity.accept(packet.timestamp)) {
        return ::media::Result<MediaRtpDepacketizerResult>::success(MediaRtpDepacketizerResult{allocation()});
    }
    if (!m_timestamp) m_timestamp = packet.timestamp;
    auto capacity = rtpAccessUnitNalCapacity(
        m_accessUnit.size(), m_maximumAccessUnitBytes);
    if (!capacity) {
        return ::media::Result<MediaRtpDepacketizerResult>::failure(capacity.error());
    }
    auto parsed = m_nalParser.push(packet, capacity.value());
    if (!parsed) {
        return ::media::Result<MediaRtpDepacketizerResult>::failure(
            parsed.error());
    }
    if (parsed.value().discardedFragment) {
        discontinuity(MediaRtpDamagedAccessUnit{packet.timestamp});
        return ::media::Result<MediaRtpDepacketizerResult>::success(MediaRtpDepacketizerResult{allocation()});
    }
    for (const auto& nal : parsed.value().nalUnits) {
        const auto bytes = nal.bytes();
        if (bytes.empty()) {
            return ::media::Result<MediaRtpDepacketizerResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "H264 RTP parser produced an empty NAL unit"));
        }
        if (!m_keyFrame && (bytes[0] & 0x1f) == 5) {
            // The first unsigned Exp-Golomb value in an IDR slice is
            // first_mb_in_slice. A leading one proves macroblock zero.
            if (m_verifyMemberStart && (bytes.size() < 2 || !(bytes[1] & 0x80))) {
                discontinuity(MediaRtpDamagedAccessUnit{packet.timestamp});
                return ::media::Result<MediaRtpDepacketizerResult>::success(
                    MediaRtpDepacketizerResult{allocation()});
            }
            m_keyFrame = true;
        }
        if (auto status = appendRtpAccessUnitNal(
                m_accessUnit, bytes, m_maximumAccessUnitBytes); !status) {
            return ::media::Result<MediaRtpDepacketizerResult>::failure(status.error());
        }
    }
    if (!packet.marker) {
        return ::media::Result<MediaRtpDepacketizerResult>::success(MediaRtpDepacketizerResult{allocation()});
    }
    return finish(packet);
}

::media::Result<MediaRtpDepacketizerResult> MediaH264RtpDepacketizer::finish(
    const MediaRtpPacket& packet)
{
    if (m_accessUnit.empty()) {
        discontinuity(MediaRtpDiscontinuityReason::SequenceGap);
        return ::media::Result<MediaRtpDepacketizerResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "H264 marker closed an incomplete access unit"));
    }
    auto unit = makeRtpAccessUnit(std::move(m_accessUnit), packet.timestamp,
                                  m_config.clockRate, 0, m_keyFrame);
    m_accessUnit.clear();
    m_timestamp.reset();
    m_keyFrame = false;
    m_verifyMemberStart = false;
    if (!unit) {
        return ::media::Result<MediaRtpDepacketizerResult>::failure(
            unit.error());
    }
    MediaRtpDepacketizerResult result{allocation()};
    result.accessUnits.push_back(std::move(unit).value());
    return ::media::Result<MediaRtpDepacketizerResult>::success(
        std::move(result));
}

void MediaH264RtpDepacketizer::discontinuity(MediaRtpAssemblyReset cause) noexcept
{
    m_continuity.reset(cause);
    m_verifyMemberStart = std::holds_alternative<MediaRtpMemberStart>(cause);
    m_nalParser.discontinuity();
    m_accessUnit.clear();
    m_timestamp.reset();
    m_keyFrame = false;
}

} // namespace media::ffmpeg::graph
