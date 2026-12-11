#include "internal/graph/protocol/rtp/MediaRtpVideoFrameRateObserver.h"

#include <algorithm>
#include <limits>
#include <numeric>

namespace media::ffmpeg::graph {

MediaRtpVideoFrameRateObserver::MediaRtpVideoFrameRateObserver(
    int clockRate) noexcept
    : m_clockRate(clockRate)
{
}

::media::Result<MediaRtpVideoFrameRateObserver>
MediaRtpVideoFrameRateObserver::create(int clockRate)
{
    if (clockRate <= 0) {
        return ::media::Result<MediaRtpVideoFrameRateObserver>::failure(
            ::media::ErrorInfo::invalidArgument(
                "RTP video frame-rate observation requires a positive clock rate"));
    }
    return ::media::Result<MediaRtpVideoFrameRateObserver>::success(
        MediaRtpVideoFrameRateObserver(clockRate));
}

::media::Status MediaRtpVideoFrameRateObserver::observe(
    const MediaRtpPacket& packet)
{
    if (!m_ssrc || *m_ssrc != packet.ssrc) {
        discontinuity();
        m_ssrc = packet.ssrc;
    }
    if (!packet.marker) {
        return ::media::Status::success();
    }
    const auto end = m_frameTimestamps.begin() + m_frameCount;
    if (std::find(m_frameTimestamps.begin(), end, packet.timestamp) != end)
        return ::media::Status::success();
    if (m_frameCount == m_frameTimestamps.size()) {
        std::move(m_frameTimestamps.begin() + 1, end, m_frameTimestamps.begin());
        --m_frameCount;
    }
    m_frameTimestamps[m_frameCount++] = packet.timestamp;
    if (m_frameCount < m_frameTimestamps.size()) return ::media::Status::success();

    // RTP video uses presentation timestamps even in transmission order. Map
    // this local window across 32-bit wrap before sorting in presentation order.
    std::array<std::int64_t, 4> presentation{};
    for (std::size_t i = 0; i < presentation.size(); ++i) {
        presentation[i] = static_cast<std::int32_t>(m_frameTimestamps[i] - m_frameTimestamps.front());
    }
    std::sort(presentation.begin(), presentation.end());
    std::array<std::uint32_t, 3> intervals{};
    for (std::size_t i = 0; i < intervals.size(); ++i)
        intervals[i] = static_cast<std::uint32_t>(presentation[i + 1] - presentation[i]);
    std::sort(intervals.begin(), intervals.end());
    const auto delta = intervals[intervals.size() / 2];
    const std::uint32_t divisor = std::gcd(
        static_cast<std::uint32_t>(m_clockRate), delta);
    const std::uint32_t numerator =
        static_cast<std::uint32_t>(m_clockRate) / divisor;
    const std::uint32_t denominator = delta / divisor;
    if (numerator > static_cast<std::uint32_t>(
            (std::numeric_limits<int>::max)()) ||
        denominator > static_cast<std::uint32_t>(
            (std::numeric_limits<int>::max)())) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "observed RTP video frame rate is not representable"));
    }
    m_frameRate = MediaRational{
        static_cast<int>(numerator), static_cast<int>(denominator)};
    return ::media::Status::success();
}

void MediaRtpVideoFrameRateObserver::discontinuity() noexcept
{
    m_ssrc.reset();
    m_frameCount = 0;
    m_frameRate.reset();
}

std::optional<MediaRational>
MediaRtpVideoFrameRateObserver::frameRate() const noexcept
{
    return m_frameRate;
}

} // namespace media::ffmpeg::graph
