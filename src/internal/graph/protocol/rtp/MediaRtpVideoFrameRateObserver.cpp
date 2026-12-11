#include "internal/graph/protocol/rtp/MediaRtpVideoFrameRateObserver.h"

#include "internal/graph/protocol/codec/MediaH264SpsCodedSizeParser.h"
#include "internal/graph/protocol/codec/MediaHevcSpsCodedSizeParser.h"

#include <algorithm>
#include <limits>
#include <numeric>
#include <type_traits>

namespace media::ffmpeg::graph {

MediaRtpVideoFrameRateObserver::MediaRtpVideoFrameRateObserver(
    int clockRate, std::uint32_t maximumReorderedPictures) noexcept
    : m_clockRate(clockRate), m_maximumReorderedPictures(maximumReorderedPictures)
{
}

::media::Result<MediaRtpVideoFrameRateObserver>
MediaRtpVideoFrameRateObserver::create(
    int clockRate, const MediaRtpVideoSignalingFacts& signaling)
{
    if (clockRate <= 0) {
        return ::media::Result<MediaRtpVideoFrameRateObserver>::failure(
            ::media::ErrorInfo::invalidArgument(
                "RTP video frame-rate observation requires a positive clock rate"));
    }
    std::optional<std::uint32_t> maximumReorderedPictures;
    auto parsed = std::visit([&](const auto& facts) {
        using Facts = std::decay_t<decltype(facts)>;
        if constexpr (std::is_same_v<Facts, MediaH264SignalingFacts>)
            return MediaH264SpsCodedSizeParser::parse(facts.sps, nullptr, nullptr, &maximumReorderedPictures);
        else
            return MediaHevcSpsCodedSizeParser::parse(facts.sps, nullptr, nullptr, &maximumReorderedPictures);
    }, signaling);
    if (!parsed) return ::media::Result<MediaRtpVideoFrameRateObserver>::failure(parsed.error());
    if (!maximumReorderedPictures || *maximumReorderedPictures > 32)
        return ::media::Result<MediaRtpVideoFrameRateObserver>::failure(
            ::media::ErrorInfo::unsupported("RTP cadence requires a validated picture-reorder bound"));
    return ::media::Result<MediaRtpVideoFrameRateObserver>::success(
        MediaRtpVideoFrameRateObserver(clockRate, *maximumReorderedPictures));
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
    // RFC 6184/7798 timestamps describe presentation, whereas ordered RTP
    // packets still arrive in decoding order. The SPS bound, not an arbitrary
    // sample length, decides when a presentation timestamp may be released.
    if (m_previousTimestamp) {
        const auto delta = static_cast<std::int32_t>(packet.timestamp - *m_previousTimestamp);
        if ((delta > 0 && m_unwrappedTimestamp > (std::numeric_limits<std::int64_t>::max)() - delta) ||
            (delta < 0 && m_unwrappedTimestamp < (std::numeric_limits<std::int64_t>::min)() - delta))
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument("RTP presentation timestamp overflow"));
        m_unwrappedTimestamp += delta;
    }
    m_previousTimestamp = packet.timestamp;
    const auto pendingEnd = m_pendingPresentation.begin() + m_pendingCount;
    if ((m_lastPresentation && m_unwrappedTimestamp == *m_lastPresentation) ||
        std::find(m_pendingPresentation.begin(), pendingEnd, m_unwrappedTimestamp) != pendingEnd)
        return ::media::Status::success();
    m_pendingPresentation[m_pendingCount++] = m_unwrappedTimestamp;
    if (m_pendingCount <= m_maximumReorderedPictures) return ::media::Status::success();
    const auto earliest = std::min_element(m_pendingPresentation.begin(),
        m_pendingPresentation.begin() + m_pendingCount);
    const auto presentation = *earliest;
    *earliest = m_pendingPresentation[--m_pendingCount];
    if (m_lastPresentation && presentation <= *m_lastPresentation)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "RTP presentation order exceeds the signaled picture-reorder bound"));
    m_lastPresentation = presentation;
    if (m_frameCount == m_frameTimestamps.size()) {
        std::move(m_frameTimestamps.begin() + 1, m_frameTimestamps.end(), m_frameTimestamps.begin());
        --m_frameCount;
    }
    m_frameTimestamps[m_frameCount++] = presentation;
    if (m_frameCount < m_frameTimestamps.size()) return ::media::Status::success();
    std::array<std::uint32_t, 3> intervals{};
    for (std::size_t i = 0; i < intervals.size(); ++i) {
        const auto interval = m_frameTimestamps[i + 1] - m_frameTimestamps[i];
        if (interval <= 0 || interval > (std::numeric_limits<std::int32_t>::max)())
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "RTP presentation interval is not representable"));
        intervals[i] = static_cast<std::uint32_t>(interval);
    }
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
    m_pendingCount = 0;
    m_previousTimestamp.reset();
    m_unwrappedTimestamp = 0;
    m_lastPresentation.reset();
    m_frameRate.reset();
}

std::optional<MediaRational>
MediaRtpVideoFrameRateObserver::frameRate() const noexcept
{
    return m_frameRate;
}

} // namespace media::ffmpeg::graph
