#pragma once

#include "internal/graph/protocol/rtp/MediaRtpPacketParser.h"
#include "media_transcode/Result.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace media::ffmpeg::graph {

enum class MediaRtpDiscontinuityReason {
    SequenceGap,
    SsrcChanged,
    PayloadTypeChanged
};

struct MediaRtpDiscontinuity final {
    MediaRtpDiscontinuityReason reason;
    uint16_t firstMissingSequence;
    uint16_t resumedSequence;
};

struct MediaRtpReorderConfig final {
    std::size_t windowPackets;
    std::chrono::nanoseconds maximumDelay;
    uint8_t payloadType;
};

struct MediaRtpReorderResult final {
    std::vector<MediaRtpPacket> packets;
    std::vector<MediaRtpDiscontinuity> discontinuities;
    bool duplicate = false;
};

class MediaRtpReorderBuffer final {
public:
    // Exact stored value is shared with the allocation-layout planner.
    struct Entry final {
        MediaRtpPacket packet;
        std::chrono::steady_clock::time_point receivedAt;
    };
    using StoredValue = std::pair<const std::uint16_t, Entry>;
    explicit MediaRtpReorderBuffer(MediaRtpReorderConfig config);
    // After a confirmed departure, a lone packet from the old identity is
    // not a restart. A false result retains at most one reorder entry.
    ::media::Result<bool> confirmRestart(MediaRtpPacket& packet,
        std::chrono::steady_clock::time_point receivedAt, std::chrono::nanoseconds lifetime);
    ::media::Result<MediaRtpReorderResult> push(MediaRtpPacket packet,
                                                std::chrono::steady_clock::time_point receivedAt);
    std::optional<std::chrono::steady_clock::time_point> nextDeadline() const noexcept;
    ::media::Result<MediaRtpReorderResult> expire(std::chrono::steady_clock::time_point now);
    // At the end of a finite observation no further packets can fill this gap.
    MediaRtpReorderResult releaseNextRun();
    bool isBoundedSequenceGap(const MediaRtpDiscontinuity& gap) const noexcept
    {
        const auto missing = static_cast<std::uint16_t>(gap.resumedSequence - gap.firstMissingSequence);
        return gap.reason == MediaRtpDiscontinuityReason::SequenceGap && missing > 0 && missing <= m_config.windowPackets;
    }
    void reset() noexcept;
    std::size_t windowPackets() const noexcept { return m_config.windowPackets; }
    std::size_t bufferedPackets() const noexcept { return m_pending.size(); }
    std::optional<uint32_t> sourceSsrc() const noexcept { return m_ssrc; }

private:
    void drainContiguous(MediaRtpReorderResult& result);
    std::map<uint16_t, Entry>::const_iterator nearestPending() const noexcept;

    MediaRtpReorderConfig m_config;
    std::optional<uint16_t> m_expected;
    std::optional<uint32_t> m_ssrc;
    std::optional<std::chrono::steady_clock::time_point> m_restartDeadline;
    std::map<uint16_t, Entry> m_pending;
};

} // namespace media::ffmpeg::graph
