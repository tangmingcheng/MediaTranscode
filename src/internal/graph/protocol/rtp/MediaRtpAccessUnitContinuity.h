#pragma once

#include "internal/graph/protocol/rtp/MediaRtpReorderBuffer.h"

#include <cstdint>
#include <optional>
#include <variant>

namespace media::ffmpeg::graph {

// A new member has no earlier partial AU. A wire gap has an unknown
// boundary, while a damaged AU can be suppressed by its exact timestamp.
struct MediaRtpMemberStart final {};
struct MediaRtpDamagedAccessUnit final { std::uint32_t timestamp; };
using MediaRtpAssemblyReset = std::variant<MediaRtpDiscontinuityReason,
    MediaRtpMemberStart, MediaRtpDamagedAccessUnit>;

class MediaRtpAccessUnitContinuity final {
public:
    void reset(const MediaRtpAssemblyReset& cause) noexcept
    {
        m_waitingForBoundary = !std::holds_alternative<MediaRtpMemberStart>(cause);
        m_unprovenTimestamp.reset();
        if (const auto* damaged = std::get_if<MediaRtpDamagedAccessUnit>(&cause))
            m_unprovenTimestamp = damaged->timestamp;
    }

    bool suppresses(std::uint32_t timestamp) const noexcept
    { return m_unprovenTimestamp == timestamp; }

    bool accept(std::uint32_t timestamp) noexcept
    {
        if (!m_waitingForBoundary) return true;
        if (!m_unprovenTimestamp) m_unprovenTimestamp = timestamp;
        if (*m_unprovenTimestamp == timestamp) return false;
        // After a sequence gap the first resumed AU may have lost its prefix.
        // Only a subsequent, continuously received timestamp proves a boundary.
        m_waitingForBoundary = false;
        m_unprovenTimestamp.reset();
        return true;
    }

private:
    bool m_waitingForBoundary = false;
    std::optional<std::uint32_t> m_unprovenTimestamp;
};

} // namespace media::ffmpeg::graph
