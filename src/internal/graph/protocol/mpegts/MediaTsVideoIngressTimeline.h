#pragma once

#include "internal/graph/time/MediaVideoIngressInterval.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"

extern "C" {
#include <libavcodec/packet.h>
#include <libavutil/common.h>
}

#include <algorithm>
#include <optional>
#include <string>

namespace media::ffmpeg::graph {

// Video-only routes have no A/V clock binder. Keep one translation per
// validated program-clock generation, preserving composition offsets.
class MediaTsVideoIngressTimeline final {
public:
    ::media::Status project(AVPacket& packet, std::uint64_t generation, std::int64_t receivedAtNs)
    {
        const auto timestamp = packet.pts != AV_NOPTS_VALUE ? packet.pts : packet.dts;
        if (timestamp == AV_NOPTS_VALUE || packet.time_base.num != 1 || packet.time_base.den <= 0)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "TS video timeline requires packet time and clock rate"));
        auto offset = m_offset;
        if (m_generation && generation != *m_generation) {
            if (generation < *m_generation)
                return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                    "TS video timeline generation regressed"));
            auto gap = mediaVideoIngressInterval(m_lastReceivedNs, receivedAtNs, packet.time_base.den);
            if (!gap) return ::media::Status::failure(gap.error());
            const auto anchor = av_sat_add64(m_highWater, gap.value());
            offset = av_sat_sub64(anchor, timestamp);
            if (!representable(anchor) || !representable(offset)) return overflow();
        }
        const auto translate = [offset](std::int64_t value) {
            return value == AV_NOPTS_VALUE ? value : av_sat_add64(value, offset);
        };
        const auto pts = translate(packet.pts);
        const auto dts = translate(packet.dts);
        if ((packet.pts != AV_NOPTS_VALUE && !representable(pts)) ||
            (packet.dts != AV_NOPTS_VALUE && !representable(dts))) return overflow();
        if (m_generation && generation != *m_generation &&
            mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) {
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                "ts_video_timeline generation=" + std::to_string(generation) +
                " receiver_gap_ns=" + std::to_string(receivedAtNs - m_lastReceivedNs) +
                " previous_high_water=" + std::to_string(m_highWater) +
                " raw_pts=" + std::to_string(packet.pts) + " pts=" + std::to_string(pts) +
                " raw_dts=" + std::to_string(packet.dts) + " dts=" + std::to_string(dts) +
                " clock_rate=" + std::to_string(packet.time_base.den));
        }
        packet.pts = pts;
        packet.dts = dts;
        m_offset = offset;
        m_generation = generation;
        m_highWater = (std::max)(m_highWater, pts != AV_NOPTS_VALUE ? pts : dts);
        m_lastReceivedNs = (std::max)(m_lastReceivedNs, receivedAtNs);
        return ::media::Status::success();
    }

private:
    static bool representable(std::int64_t value) noexcept
    {
        return value != AV_NOPTS_VALUE && value != (std::numeric_limits<std::int64_t>::max)();
    }
    static ::media::Status overflow()
    {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "TS video timeline exceeds packet timestamp range"));
    }
    std::optional<std::uint64_t> m_generation;
    std::int64_t m_highWater = AV_NOPTS_VALUE;
    std::int64_t m_lastReceivedNs = 0;
    std::int64_t m_offset = 0;
};

} // namespace media::ffmpeg::graph
