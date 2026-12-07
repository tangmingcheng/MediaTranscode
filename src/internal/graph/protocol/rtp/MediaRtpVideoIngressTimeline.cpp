#include "internal/graph/protocol/rtp/MediaRtpVideoIngressTimeline.h"
#include "internal/graph/protocol/rtp/MediaRtpPacketTimestampAligner.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <algorithm>
#include <limits>
#include <string>

namespace media::ffmpeg::graph {

::media::Result<std::int64_t> MediaRtpVideoIngressTimeline::observe(
    std::uint64_t generation, std::uint32_t timestamp, std::int64_t receivedAtNs)
{
    using Result = ::media::Result<std::int64_t>;
    if (receivedAtNs <= 0 || m_clockRate <= 0)
        return Result::failure(::media::ErrorInfo::invalidArgument("RTP video timeline requires receiver and clock-rate facts"));
    Point point{generation, timestamp, timestamp, timestamp, receivedAtNs};
    if (m_last) {
        const bool changed = generation != m_last->generation;
        std::int64_t delta;
        if (changed) {
            if (generation < m_last->generation || receivedAtNs <= m_last->receivedAtNs)
                return Result::failure(::media::ErrorInfo::invalidArgument("RTP video generation has no forward ingress interval"));
            auto elapsed = MediaCheckedArithmetic::ceilScale(
                static_cast<std::uint64_t>(receivedAtNs - m_last->receivedAtNs),
                m_clockRate, 1'000'000'000, "RTP video receiver interval");
            if (!elapsed) return Result::failure(elapsed.error());
            if (elapsed.value() > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()))
                return Result::failure(::media::ErrorInfo::invalidArgument("RTP video receiver interval exceeds packet timestamp range"));
            delta = static_cast<std::int64_t>(elapsed.value());
        } else {
            auto distance = MediaRtpPacketTimestampAligner::signedDistance(timestamp, m_last->timestamp);
            if (!distance) return Result::failure(distance.error());
            delta = distance.value();
            point.receivedAtNs = (std::max)(point.receivedAtNs, m_last->receivedAtNs);
        }
        const auto base = changed ? m_last->presentationHighWater : m_last->presentationTicks;
        if ((delta > 0 && base > (std::numeric_limits<std::int64_t>::max)() - delta) ||
            (delta < 0 && base <= (std::numeric_limits<std::int64_t>::min)() - delta))
            return Result::failure(::media::ErrorInfo::invalidArgument("RTP video timeline exceeds packet timestamp range"));
        point.presentationTicks = base + delta;
        point.presentationHighWater = (std::max)(m_last->presentationHighWater, point.presentationTicks);
        if (changed && mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State))
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                "rtp_video_timeline generation=" + std::to_string(generation) +
                " previous_pts=" + std::to_string(base) + " raw_rtp_ticks=" + std::to_string(timestamp) +
                " pts=" + std::to_string(point.presentationTicks) +
                " receiver_gap_ns=" + std::to_string(receivedAtNs - m_last->receivedAtNs));
    }
    m_last = point;
    return Result::success(point.presentationTicks);
}

} // namespace media::ffmpeg::graph
