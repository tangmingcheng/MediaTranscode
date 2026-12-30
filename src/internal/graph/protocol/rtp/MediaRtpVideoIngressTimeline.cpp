#include "internal/graph/protocol/rtp/MediaRtpVideoIngressTimeline.h"
#include "internal/graph/protocol/rtp/MediaRtpPacketTimestampAligner.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/time/MediaVideoIngressInterval.h"
#include <algorithm>
#include <limits>
#include <string>

namespace media::ffmpeg::graph {

void MediaRtpVideoIngressTimeline::startSegment(
    std::uint64_t generation, std::int64_t frameTicks) noexcept
{
    m_segmentStart = SegmentStart{generation, frameTicks};
}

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
            if (generation < m_last->generation)
                return Result::failure(::media::ErrorInfo::invalidArgument("RTP video generation regressed"));
            // Only a completed ordered departure can put the new IDR before
            // (or in the same receive batch as) the old presentation tail.
            // Join at the exclusive end of the old segment, preserving real
            // gaps and original packet observations for latency accounting.
            const bool ordered = m_segmentStart && generation == m_segmentStart->generation;
            if (ordered && receivedAtNs <= m_last->receivedAtNs) {
                delta = m_segmentStart->frameTicks;
            } else {
                auto elapsed = mediaVideoIngressInterval(m_last->receivedAtNs, receivedAtNs, m_clockRate);
                if (!elapsed) return Result::failure(elapsed.error());
                delta = ordered ? (std::max)(elapsed.value(), m_segmentStart->frameTicks) : elapsed.value();
            }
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
                " receiver_gap_ns=" + std::to_string(receivedAtNs - m_last->receivedAtNs) +
                " presentation_gap_ticks=" + std::to_string(delta));
    }
    m_segmentStart.reset();
    m_last = point;
    return Result::success(point.presentationTicks);
}

} // namespace media::ffmpeg::graph
