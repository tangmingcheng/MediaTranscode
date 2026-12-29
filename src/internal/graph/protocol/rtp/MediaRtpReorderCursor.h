#pragma once

#include "internal/graph/protocol/rtp/MediaRtpReorderBuffer.h"

#include <optional>
#include <type_traits>

namespace media::ffmpeg::graph {

// One push can release a contiguous prefix, expire a gap and release another
// run. Deliver the gap immediately before its resumed sequence, including
// across wrap. Keep the original batch alive and stationary while visiting it.
template<class Batch>
class MediaRtpReorderCursor final {
    using Packet = std::conditional_t<std::is_const_v<Batch>, const MediaRtpPacket, MediaRtpPacket>;
public:
    struct Event final {
        const MediaRtpDiscontinuity* gap;
        Packet* packet;
    };

    explicit MediaRtpReorderCursor(Batch& batch) noexcept : m_batch(batch) {}

    std::optional<Event> next() noexcept
    {
        auto& packets = m_batch.packets;
        const auto& gaps = m_batch.discontinuities;
        if (m_gap < gaps.size() && (m_packet == packets.size() ||
                packets[m_packet].sequenceNumber == gaps[m_gap].resumedSequence))
            return Event{&gaps[m_gap++], nullptr};
        if (m_packet == packets.size()) return std::nullopt;
        return Event{nullptr, &packets[m_packet++]};
    }

private:
    Batch& m_batch;
    std::size_t m_packet = 0;
    std::size_t m_gap = 0;
};

} // namespace media::ffmpeg::graph
