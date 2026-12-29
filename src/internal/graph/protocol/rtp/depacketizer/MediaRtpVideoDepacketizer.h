#pragma once

#include "internal/graph/protocol/rtp/MediaRtpDepacketizer.h"
#include "internal/graph/protocol/rtp/MediaRtpNalUnitParser.h"

#include <utility>

namespace media::ffmpeg::graph {

enum class MediaRtpVideoPicture { Dependent, RandomAccess, DiscardLeading, Rasl };

// Both non-interleaved video packetizations have a single in-flight AU. The
// codec traits own just the slice syntax and random-access picture rules.
template<class Parser, class Picture>
class MediaRtpVideoDepacketizer final : public MediaRtpDepacketizer {
public:
    MediaRtpVideoDepacketizer(const MediaRtpDepacketizerConfig& config,
                              std::size_t maximumAccessUnitBytes, MediaLineageAllocationScope allocation)
        : MediaRtpDepacketizer(std::move(allocation)), m_clockRate(config.clockRate),
          m_maximumAccessUnitBytes(maximumAccessUnitBytes), m_parser(config.payloadType)
    {
    }

    ::media::Result<MediaRtpDepacketizerResult> push(const MediaRtpPacket& packet) override
    {
        using Result = ::media::Result<MediaRtpDepacketizerResult>;
        MediaRtpDepacketizerResult result{allocation()};
        if (m_timestamp && *m_timestamp != packet.timestamp) {
            // Even a lone first FU owns a timestamp before it yields any NAL.
            result.abandonedTimestamp = m_timestamp;
            discontinuity(MediaRtpDamagedAccessUnit{*m_timestamp});
        }
        if (!m_continuity.accept(packet.timestamp)) return Result::success(std::move(result));
        const auto reject = [&](const ::media::ErrorInfo& error) {
            discontinuity(MediaRtpDiscontinuityReason::SequenceGap);
            return Result::failure(error);
        };
        const auto discard = [&](MediaRtpVideoDamage damage) {
            discontinuity(MediaRtpDamagedAccessUnit{packet.timestamp});
            result.damage = damage;
            return Result::success(std::move(result));
        };
        auto capacity = rtpAccessUnitNalCapacity(m_accessUnit.size(), m_maximumAccessUnitBytes);
        if (!capacity) return reject(capacity.error());
        auto parsed = m_parser.push(packet, capacity.value());
        if (!parsed) return reject(parsed.error());
        if (parsed.value().damage) return discard(*parsed.value().damage);
        // An ignored unit cannot start an AU. Its RTP marker may close
        // a picture already assembled at the same timestamp.
        if (parsed.value().reservedOnly && !m_timestamp)
            return Result::success(std::move(result));
        m_timestamp = packet.timestamp;
        for (const auto& nal : parsed.value().nalUnits) {
            const auto bytes = nal.bytes();
            if (bytes.size() < Picture::headerBytes)
                return reject(::media::ErrorInfo::internalError("RTP NAL parser returned an incomplete header"));
            if (auto damage = m_picture.observe(bytes)) return discard(*damage);
            if (auto status = appendRtpAccessUnitNal(m_accessUnit, bytes, m_maximumAccessUnitBytes); !status)
                return reject(status.error());
        }
        if (!packet.marker) return Result::success(std::move(result));
        if (m_accessUnit.empty() || m_parser.hasIncompleteFragment())
            return discard({Picture::incompleteMarker, std::nullopt});

        const auto picture = m_picture.finish();
        m_timestamp.reset();
        if (picture == MediaRtpVideoPicture::DiscardLeading) {
            m_accessUnit.clear();
            result.skippedLeadingPicture = true;
            return Result::success(std::move(result));
        }
        auto unit = makeRtpAccessUnit(std::move(m_accessUnit), packet.timestamp,
                                      m_clockRate, 0, picture == MediaRtpVideoPicture::RandomAccess);
        m_accessUnit.clear();
        if (!unit) return reject(unit.error());
        unit.value().rasl = picture == MediaRtpVideoPicture::Rasl;
        result.accessUnits.push_back(std::move(unit).value());
        return Result::success(std::move(result));
    }

    void discontinuity(MediaRtpAssemblyReset cause) noexcept override
    {
        m_continuity.reset(cause);
        m_parser.discontinuity();
        m_accessUnit.clear();
        m_timestamp.reset();
        m_picture = Picture{};
    }

    MediaRtpAssemblyState assemblyState() const noexcept override
    {
        return m_timestamp ? MediaRtpAssemblyState::Incomplete : MediaRtpAssemblyState::Empty;
    }

private:
    int m_clockRate;
    std::size_t m_maximumAccessUnitBytes;
    Parser m_parser;
    Picture m_picture;
    std::vector<std::uint8_t> m_accessUnit;
    std::optional<std::uint32_t> m_timestamp;
};

} // namespace media::ffmpeg::graph
