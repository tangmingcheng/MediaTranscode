#include "internal/graph/protocol/rtp/MediaRtpNalUnitParser.h"

#include <algorithm>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

bool reservedH264Type(std::uint8_t type) noexcept
{
    return type == 0 || type == 30 || type == 31;
}

bool validH264NalHeader(std::uint8_t header) noexcept
{
    const std::uint8_t type = header & 0x1f;
    return (header & 0x80) == 0 && type >= 1 && type <= 23;
}

bool validHevcNalHeader(const std::uint8_t* data) noexcept
{
    return (data[0] & 0x80) == 0 && (data[1] & 0x07) != 0;
}

auto hevcLayerAndTid(const std::uint8_t* data) noexcept
{
    return std::pair{((data[0] & 1) << 5) | (data[1] >> 3), data[1] & 7};
}

using Batch = ::media::Result<MediaRtpNalUnitBatch>;

template<class Parser>
Batch damaged(Parser& parser, const MediaRtpPacket& packet,
              std::string_view reason, MediaRtpVideoDamage::Header header)
{
    // No part of a corrupt aggregation or interrupted FU can escape, even
    // when earlier entries in the same datagram looked like parameter sets.
    parser.discontinuity();
    MediaRtpNalUnitBatch batch;
    batch.timestamp = packet.timestamp;
    batch.marker = packet.marker;
    batch.damage = MediaRtpVideoDamage{reason, header};
    return Batch::success(std::move(batch));
}

} // namespace

MediaRtpNalUnit::MediaRtpNalUnit(std::span<const std::uint8_t> bytes)
    : m_borrowed(bytes)
{
}

MediaRtpNalUnit::MediaRtpNalUnit(std::vector<std::uint8_t> bytes)
    : m_owned(std::move(bytes)), m_ownsBytes(true)
{
}

MediaRtpNalUnit MediaRtpNalUnit::borrowed(std::span<const std::uint8_t> bytes)
{
    return MediaRtpNalUnit(bytes);
}

MediaRtpNalUnit MediaRtpNalUnit::owned(std::vector<std::uint8_t> bytes)
{
    return MediaRtpNalUnit(std::move(bytes));
}

std::span<const std::uint8_t> MediaRtpNalUnit::bytes() const noexcept
{
    return m_ownsBytes ? std::span<const std::uint8_t>(m_owned) : m_borrowed;
}

MediaH264RtpNalUnitParser::MediaH264RtpNalUnitParser(
    std::uint8_t payloadType) noexcept
    : m_payloadType(payloadType)
{
}

::media::Result<MediaRtpNalUnitBatch> MediaH264RtpNalUnitParser::push(
    const MediaRtpPacket& packet, std::size_t maximumNalUnitBytes)
{
    if (maximumNalUnitBytes == 0) {
        return Batch::failure(::media::ErrorInfo::invalidArgument(
            "H264 RTP requires an explicit NAL byte capacity"));
    }
    if (packet.payloadType != m_payloadType) {
        return Batch::failure(::media::ErrorInfo::invalidArgument("H264 RTP packet has invalid payload identity or empty payload"));
    }
    if (packet.payload.empty()) {
        return damaged(*this, packet, "H264 RTP packet has invalid payload identity or empty payload", {0, 1});
    }
    MediaRtpNalUnitBatch result;
    result.timestamp = packet.timestamp;
    result.marker = packet.marker;
    const std::uint8_t type = packet.payload[0] & 0x1f;
    // RFC 6184 sections 5.4 and 5.8: ignore reserved NALs in every
    // representation. A different packet inside an active FU still breaks
    // the required consecutive run and invalidates that picture.
    const bool reservedFragment = type == 28 && packet.payload.size() >= 2 &&
        reservedH264Type(packet.payload[1] & 0x1f);
    if (reservedH264Type(type) || reservedFragment) {
        if (m_fragmentHeader)
            return damaged(*this, packet, "H264 reserved type interrupted FU-A", {reservedFragment ? 1u : 0u, 1});
        result.reservedOnly = true;
        return Batch::success(std::move(result));
    }
    if ((packet.payload[0] & 0x80) != 0) {
        return damaged(*this, packet, "H264 RTP NAL forbidden_zero_bit is set", {0, 1});
    }

    if (type >= 1 && type <= 23) {
        if (m_fragmentHeader) {
            return damaged(*this, packet, "H264 single NAL interrupted FU-A", {0, 1});
        }
        result.nalUnits.push_back(MediaRtpNalUnit::borrowed(packet.payload));
        return Batch::success(std::move(result));
    }
    if (type == 24) {
        if (m_fragmentHeader) {
            return damaged(*this, packet, "H264 STAP-A interrupted FU-A", {0, 1});
        }
        if (packet.payload.size() == 1) {
            return damaged(*this, packet, "H264 STAP-A contains no NAL units", {0, 1});
        }
        std::size_t offset = 1;
        while (offset < packet.payload.size()) {
            if (packet.payload.size() - offset < 2) {
                return damaged(*this, packet, "H264 STAP-A truncated NAL length", {offset, 2});
            }
            const std::size_t length =
                (static_cast<std::size_t>(packet.payload[offset]) << 8) |
                packet.payload[offset + 1];
            offset += 2;
            if (length == 0 || length > packet.payload.size() - offset) {
                return damaged(*this, packet, "H264 STAP-A invalid NAL length", {offset - 2, 2});
            }
            if (!reservedH264Type(packet.payload[offset] & 0x1f)) {
                if (!validH264NalHeader(packet.payload[offset])) {
                    return damaged(*this, packet, "H264 STAP-A contains invalid NAL header", {offset, 1});
                }
                result.nalUnits.push_back(MediaRtpNalUnit::borrowed(
                    std::span<const std::uint8_t>(packet.payload).subspan(offset, length)));
            }
            offset += length;
        }
        result.reservedOnly = result.nalUnits.empty();
        return Batch::success(std::move(result));
    }
    if (type != 28) {
        return Batch::failure(
            ::media::ErrorInfo::unsupported(
                "H264 RTP packetization type is not planned (STAP-B/MTAP/FU-B unsupported)"));
    }
    // RFC 6184 section 5.8 permits empty fragment data and requires the
    // receiver to ignore R. Both FU headers and a valid chain are mandatory.
    if (packet.payload.size() < 2) {
        return damaged(*this, packet, "H264 FU-A is truncated", {0, 1});
    }
    const std::uint8_t header = packet.payload[1];
    const bool start = (header & 0x80) != 0;
    const bool end = (header & 0x40) != 0;
    const std::uint8_t fragmentedType = header & 0x1f;
    if ((start && end) || fragmentedType > 23) {
        return damaged(*this, packet, "H264 FU-A flags are invalid", {1, 1});
    }
    const std::uint8_t nalHeader = static_cast<std::uint8_t>(
        (packet.payload[0] & 0xe0) | fragmentedType);
    if (start) {
        if (m_fragmentHeader) {
            return damaged(*this, packet, "H264 FU-A duplicate start", {1, 1});
        }
        m_fragmentHeader = nalHeader;
        m_fragmentTimestamp = packet.timestamp;
        m_fragment.clear();
        m_fragment.push_back(nalHeader);
    } else if (!m_fragmentHeader) {
        return damaged(*this, packet, "H264 FU-A continuation without start", {1, 1});
    }
    if (!m_fragmentTimestamp || *m_fragmentTimestamp != packet.timestamp ||
        *m_fragmentHeader != nalHeader) {
        return damaged(*this, packet, "H264 FU-A continuation changed timestamp, NRI, or NAL type", {0, 1});
    }
    if (m_fragment.size() > maximumNalUnitBytes ||
        packet.payload.size() - 2 > maximumNalUnitBytes - m_fragment.size()) {
        return Batch::failure(::media::ErrorInfo::invalidArgument(
            "H264 FU-A exceeds its prepared NAL byte capacity"));
    }
    m_fragment.insert(m_fragment.end(), packet.payload.begin() + 2,
                      packet.payload.end());
    if (packet.marker && !end) {
        return damaged(*this, packet, "H264 marker closed an incomplete FU-A", {1, 1});
    }
    if (end) {
        result.nalUnits.push_back(MediaRtpNalUnit::owned(std::move(m_fragment)));
        m_fragment.clear();
        m_fragmentHeader.reset();
        m_fragmentTimestamp.reset();
    }
    return Batch::success(std::move(result));
}

void MediaH264RtpNalUnitParser::discontinuity() noexcept
{
    m_fragment.clear();
    m_fragmentHeader.reset();
    m_fragmentTimestamp.reset();
}

MediaHevcRtpNalUnitParser::MediaHevcRtpNalUnitParser(
    std::uint8_t payloadType) noexcept
    : m_payloadType(payloadType)
{
}

::media::Result<MediaRtpNalUnitBatch> MediaHevcRtpNalUnitParser::push(
    const MediaRtpPacket& packet, std::size_t maximumNalUnitBytes)
{
    if (maximumNalUnitBytes < 2) {
        return Batch::failure(::media::ErrorInfo::invalidArgument(
            "HEVC RTP requires an explicit NAL byte capacity"));
    }
    if (packet.payloadType != m_payloadType) {
        return Batch::failure(::media::ErrorInfo::invalidArgument("HEVC RTP payload identity is invalid or truncated"));
    }
    if (packet.payload.size() < 2) {
        return damaged(*this, packet, "HEVC RTP payload identity is invalid or truncated", {0, 2});
    }
    if (!validHevcNalHeader(packet.payload.data())) {
        return damaged(*this, packet, "HEVC RTP payload NAL header is invalid", {0, 2});
    }

    MediaRtpNalUnitBatch result;
    result.timestamp = packet.timestamp;
    result.marker = packet.marker;
    const std::uint8_t type = static_cast<std::uint8_t>(
        (packet.payload[0] >> 1) & 0x3f);
    if (type <= 47) {
        if (m_fragmentHeader) {
            return damaged(*this, packet, "HEVC single NAL interrupted FU", {0, 2});
        }
        result.nalUnits.push_back(MediaRtpNalUnit::borrowed(packet.payload));
        return Batch::success(std::move(result));
    }
    if (type == 48) {
        if (m_fragmentHeader) {
            return damaged(*this, packet, "HEVC AP interrupted FU", {0, 2});
        }
        if (packet.payload.size() == 2) {
            return damaged(*this, packet, "HEVC AP contains no NAL units", {0, 2});
        }
        // RFC 7798 section 4.4.2 requires independent minima, not the
        // lexicographically smallest combined header in the aggregation.
        const auto outer = hevcLayerAndTid(packet.payload.data());
        auto minima = outer;
        std::size_t offset = 2;
        while (offset < packet.payload.size()) {
            if (packet.payload.size() - offset < 2) {
                return damaged(*this, packet, "HEVC AP truncated NAL length", {offset, 2});
            }
            const std::size_t length =
                (static_cast<std::size_t>(packet.payload[offset]) << 8) |
                packet.payload[offset + 1];
            offset += 2;
            if (length < 2 || length > packet.payload.size() - offset) {
                return damaged(*this, packet, "HEVC AP invalid NAL length", {offset - 2, 2});
            }
            const auto* data = packet.payload.data() + offset;
            const std::uint8_t aggregatedType = static_cast<std::uint8_t>(
                (data[0] >> 1) & 0x3f);
            if (!validHevcNalHeader(data) || aggregatedType > 47) {
                return damaged(*this, packet, "HEVC AP contains invalid NAL header", {offset, 2});
            }
            const auto identity = hevcLayerAndTid(data);
            if (result.nalUnits.empty()) {
                minima = identity;
            } else {
                minima.first = std::min(minima.first, identity.first);
                minima.second = std::min(minima.second, identity.second);
            }
            result.nalUnits.push_back(MediaRtpNalUnit::borrowed(
                std::span<const std::uint8_t>(packet.payload).subspan(offset, length)));
            offset += length;
        }
        if (result.nalUnits.size() < 2)
            return damaged(*this, packet, "HEVC AP requires at least two NAL units", {0, 2});
        if (outer != minima)
            return damaged(*this, packet, "HEVC AP has inconsistent LayerId or TID", {0, 2});
        return Batch::success(std::move(result));
    }
    // RFC 7798 defines PACI (50). The remaining payload structures
    // are undefined and cannot be delivered as decoder NAL units.
    if (type > 50) {
        return damaged(*this, packet, "HEVC RTP payload structure type is undefined", {0, 2});
    }
    if (type == 50) {
        return Batch::failure(
            ::media::ErrorInfo::unsupported(
                "HEVC RTP PACI or unsupported packetization mode"));
    }
    if (packet.payload.size() < 4) {
        return damaged(*this, packet, "HEVC FU is truncated", {0, 2});
    }
    const std::uint8_t fuHeader = packet.payload[2];
    const bool start = (fuHeader & 0x80) != 0;
    const bool end = (fuHeader & 0x40) != 0;
    const std::uint8_t fragmentedType = fuHeader & 0x3f;
    if ((start && end) || fragmentedType > 47) {
        return damaged(*this, packet, "HEVC FU flags are invalid", {2, 1});
    }
    const std::uint8_t reconstructedFirst = static_cast<std::uint8_t>(
        (packet.payload[0] & 0x81) | (fragmentedType << 1));
    const std::uint16_t reconstructedHeader = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(reconstructedFirst) << 8) |
        packet.payload[1]);
    if (start) {
        if (m_fragmentHeader) {
            return damaged(*this, packet, "HEVC FU duplicate start", {2, 1});
        }
        m_fragmentHeader = reconstructedHeader;
        m_fragmentTimestamp = packet.timestamp;
        m_fragment.clear();
        m_fragment.push_back(reconstructedFirst);
        m_fragment.push_back(packet.payload[1]);
    } else if (!m_fragmentHeader) {
        return damaged(*this, packet, "HEVC FU continuation without start", {2, 1});
    }
    if (!m_fragmentTimestamp || *m_fragmentTimestamp != packet.timestamp ||
        *m_fragmentHeader != reconstructedHeader) {
        return damaged(*this, packet, "HEVC FU continuation changed timestamp or NAL identity", {0, 2});
    }
    if (m_fragment.size() > maximumNalUnitBytes ||
        packet.payload.size() - 3 > maximumNalUnitBytes - m_fragment.size()) {
        return Batch::failure(::media::ErrorInfo::invalidArgument(
            "HEVC FU exceeds its prepared NAL byte capacity"));
    }
    m_fragment.insert(m_fragment.end(), packet.payload.begin() + 3,
                      packet.payload.end());
    if (packet.marker && !end) {
        return damaged(*this, packet, "HEVC marker closed an incomplete FU", {2, 1});
    }
    if (end) {
        result.nalUnits.push_back(MediaRtpNalUnit::owned(std::move(m_fragment)));
        m_fragment.clear();
        m_fragmentHeader.reset();
        m_fragmentTimestamp.reset();
    }
    return Batch::success(std::move(result));
}

void MediaHevcRtpNalUnitParser::discontinuity() noexcept
{
    m_fragment.clear();
    m_fragmentHeader.reset();
    m_fragmentTimestamp.reset();
}

} // namespace media::ffmpeg::graph
