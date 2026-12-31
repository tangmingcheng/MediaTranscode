#include "internal/graph/protocol/rtp/MediaRtpReorderBuffer.h"

#include <algorithm>
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"

namespace media::ffmpeg::graph {
namespace {

int16_t sequenceDistance(uint16_t value, uint16_t base) noexcept
{
    return static_cast<int16_t>(value - base);
}

} // namespace

MediaRtpReorderBuffer::MediaRtpReorderBuffer(MediaRtpReorderConfig config)
    : m_config(config)
{
}

::media::Result<bool> MediaRtpReorderBuffer::confirmRestart(
    MediaRtpPacket& packet, std::chrono::steady_clock::time_point receivedAt,
    std::chrono::nanoseconds lifetime)
{
    using Result = ::media::Result<bool>;
    if (m_ssrc || m_expected || packet.payloadType != m_config.payloadType ||
        !m_config.windowPackets || lifetime.count() <= 0 ||
        receivedAt > (std::chrono::steady_clock::time_point::max)() - lifetime)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "RTP restart probation requires a retired source and a finite observation interval"));

    // RFC 3550 A.1. Keep the initial packet, so confirmation also releases
    // the first fragment of the new random access unit. A duplicate does
    // not validate the source or buy another interval.
    if (m_restartDeadline && receivedAt < *m_restartDeadline) {
        const auto& [first, entry] = *m_pending.begin();
        if (entry.packet.ssrc == packet.ssrc) {
            const auto delta = sequenceDistance(packet.sequenceNumber, first);
            if (delta == 0) return Result::success(false);
            if (delta == 1) {
                m_expected = first;
                m_restartDeadline.reset();
                return Result::success(true);
            }
        }
    }
    reset();
    m_pending.emplace(packet.sequenceNumber, Entry{std::move(packet), receivedAt});
    m_restartDeadline = receivedAt + lifetime;
    return Result::success(false);
}

::media::Result<MediaRtpReorderResult> MediaRtpReorderBuffer::push(
    MediaRtpPacket packet,
    std::chrono::steady_clock::time_point receivedAt)
{
    if (m_config.windowPackets == 0 || m_config.maximumDelay.count() <= 0) {
        return ::media::Result<MediaRtpReorderResult>::failure(
            ::media::ErrorInfo::invalidArgument("RTP reorder policy must be explicit and positive"));
    }
    MediaRtpReorderResult result;
    if (packet.payloadType != m_config.payloadType) {
        result.discontinuities.push_back(MediaRtpDiscontinuity{
            MediaRtpDiscontinuityReason::PayloadTypeChanged, packet.sequenceNumber, packet.sequenceNumber});
        return ::media::Result<MediaRtpReorderResult>::success(std::move(result));
    }
    // A distinct successor was selected before the retired SSRC could
    // establish a consecutive pair. Never deliver its tentative packet.
    if (m_restartDeadline) reset();
    if (m_ssrc && *m_ssrc != packet.ssrc) {
        result.discontinuities.push_back(MediaRtpDiscontinuity{
            MediaRtpDiscontinuityReason::SsrcChanged, packet.sequenceNumber, packet.sequenceNumber});
        m_expected = packet.sequenceNumber;
        m_pending.clear();
    }
    m_ssrc = packet.ssrc;
    if (!m_expected) m_expected = packet.sequenceNumber;

    const int16_t distance = sequenceDistance(packet.sequenceNumber, *m_expected);
    if (distance < 0 || m_pending.contains(packet.sequenceNumber)) {
        result.duplicate = true;
        return ::media::Result<MediaRtpReorderResult>::success(std::move(result));
    }
    m_pending.emplace(packet.sequenceNumber, Entry{std::move(packet), receivedAt});
    drainContiguous(result);

    if (!m_pending.empty()) {
        const auto nearest = nearestPending();
        if (m_pending.size() > m_config.windowPackets) {
            if (mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State))
                mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                    "rtp_reorder_gap cause=window_exceeded ssrc=" + std::to_string(*m_ssrc) +
                    " first_missing=" + std::to_string(*m_expected) + " resumed=" + std::to_string(nearest->first) +
                    " pending=" + std::to_string(m_pending.size()) + " window=" + std::to_string(m_config.windowPackets) +
                    " observed_ns=" + std::to_string(std::chrono::duration_cast<std::chrono::nanoseconds>(receivedAt.time_since_epoch()).count()));
            result.discontinuities.push_back(MediaRtpDiscontinuity{
                MediaRtpDiscontinuityReason::SequenceGap, *m_expected, nearest->first});
            m_expected = nearest->first;
            drainContiguous(result);
        }
    }
    auto expired = expire(receivedAt);
    if (!expired) return expired;
    result.packets.insert(result.packets.end(),
                          std::make_move_iterator(expired.value().packets.begin()),
                          std::make_move_iterator(expired.value().packets.end()));
    result.discontinuities.insert(result.discontinuities.end(),
                                  expired.value().discontinuities.begin(),
                                  expired.value().discontinuities.end());
    return ::media::Result<MediaRtpReorderResult>::success(std::move(result));
}

std::map<uint16_t, MediaRtpReorderBuffer::Entry>::const_iterator
MediaRtpReorderBuffer::nearestPending() const noexcept
{
    // push admits only the forward half of the sequence space. The first
    // pending sequence after wrap is the smallest key in the map.
    const auto next = m_pending.lower_bound(*m_expected);
    return next == m_pending.end() ? m_pending.begin() : next;
}

std::optional<std::chrono::steady_clock::time_point> MediaRtpReorderBuffer::nextDeadline() const noexcept
{
    if (m_restartDeadline) return m_restartDeadline;
    if (!m_expected || m_pending.empty() || m_config.maximumDelay.count() <= 0) return std::nullopt;
    const auto oldest = std::min_element(m_pending.cbegin(), m_pending.cend(), [](const auto& lhs, const auto& rhs) {
        return lhs.second.receivedAt < rhs.second.receivedAt;
    });
    return oldest->second.receivedAt + m_config.maximumDelay;
}

::media::Result<MediaRtpReorderResult> MediaRtpReorderBuffer::expire(
    std::chrono::steady_clock::time_point now)
{
    if (m_config.windowPackets == 0 || m_config.maximumDelay.count() <= 0) {
        return ::media::Result<MediaRtpReorderResult>::failure(
            ::media::ErrorInfo::invalidArgument("RTP reorder policy must be explicit and positive"));
    }
    MediaRtpReorderResult result;
    const auto deadline = nextDeadline();
    if (!deadline || now < *deadline) {
        return ::media::Result<MediaRtpReorderResult>::success(std::move(result));
    }
    if (m_restartDeadline) {
        reset();
        return ::media::Result<MediaRtpReorderResult>::success(std::move(result));
    }
    const auto pendingCount = m_pending.size();
    result = releaseNextRun();
    const auto& gap = result.discontinuities.front();
    if (mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State))
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
            "rtp_reorder_gap cause=deadline_expired ssrc=" + std::to_string(*m_ssrc) +
            " first_missing=" + std::to_string(gap.firstMissingSequence) + " resumed=" + std::to_string(gap.resumedSequence) +
            " pending=" + std::to_string(pendingCount) + " window=" + std::to_string(m_config.windowPackets) +
            " observed_ns=" + std::to_string(std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count()) +
            " deadline_ns=" + std::to_string(std::chrono::duration_cast<std::chrono::nanoseconds>(deadline->time_since_epoch()).count()));
    return ::media::Result<MediaRtpReorderResult>::success(std::move(result));
}

MediaRtpReorderResult MediaRtpReorderBuffer::releaseNextRun()
{
    MediaRtpReorderResult result;
    if (m_restartDeadline) reset();
    if (m_pending.empty()) return result;
    const auto nearest = nearestPending();
    result.discontinuities.push_back(MediaRtpDiscontinuity{
        MediaRtpDiscontinuityReason::SequenceGap, *m_expected, nearest->first});
    m_expected = nearest->first;
    drainContiguous(result);
    return result;
}

void MediaRtpReorderBuffer::drainContiguous(MediaRtpReorderResult& result)
{
    while (m_expected) {
        auto found = m_pending.find(*m_expected);
        if (found == m_pending.end()) return;
        result.packets.push_back(std::move(found->second.packet));
        m_pending.erase(found);
        *m_expected = static_cast<uint16_t>(*m_expected + 1);
    }
}

void MediaRtpReorderBuffer::reset() noexcept
{
    m_restartDeadline.reset();
    m_expected.reset();
    m_ssrc.reset();
    m_pending.clear();
}

} // namespace media::ffmpeg::graph
