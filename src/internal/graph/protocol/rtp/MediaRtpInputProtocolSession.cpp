#include "internal/graph/protocol/rtp/MediaRtpInputProtocolSession.h"
#include "internal/graph/protocol/rtp/MediaRtpReorderCursor.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/protocol/rtp/MediaRtpDepacketizerFactory.h"
#include "internal/graph/protocol/rtp/depacketizer/MediaAacRtpDepacketizer.h"
#include "internal/graph/utils/MediaAsciiStringUtils.h"

extern "C" {
#include <libavcodec/packet.h>
}

#include <algorithm>
#include <new>
#include <limits>
#include <utility>

namespace media::ffmpeg::graph {

::media::Result<MediaRtpInputProtocolSession> MediaRtpInputProtocolSession::create(
    MediaRtpDepacketizerConfig config, MediaPreparedRtpAccessUnitEnvelope envelope,
    MediaRtpReorderConfig reorder, MediaRtpInputClockSessionConfig clock,
    std::unique_ptr<MediaRtpDepacketizer> depacketizer,
        MediaLineageAllocationScope allocation) try
{
    using Result = ::media::Result<MediaRtpInputProtocolSession>;
    if (auto status = MediaRtpDepacketizerFactory::validate(config); !status)
        return Result::failure(status.error());
    if (auto status = envelope.validate(); !status) return Result::failure(status.error());
    if (!depacketizer || !reorder.windowPackets ||
        reorder.windowPackets > (std::numeric_limits<std::size_t>::max)() / 2 - 1 ||
        reorder.maximumDelay.count() <= 0 ||
        reorder.payloadType != config.payloadType || envelope.streamKind != config.streamKind ||
        lowercaseAscii(envelope.codecName) != lowercaseAscii(config.codecName))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "RTP protocol session requires matching planned protocol contracts"));
    auto session = MediaRtpInputClockSession::create(clock, allocation);
    if (!session) return Result::failure(session.error());
    return Result::success(MediaRtpInputProtocolSession(std::move(config), std::move(envelope),
        reorder, std::move(session).value(), std::move(depacketizer), std::move(allocation)));
}
catch (const std::bad_alloc&) {
    return ::media::Result<MediaRtpInputProtocolSession>::failure(
        ::media::ErrorInfo::allocationFailed("RTP protocol session allocation failed"));
}


MediaRtpInputProtocolSession::MediaRtpInputProtocolSession(
    MediaRtpDepacketizerConfig config, MediaPreparedRtpAccessUnitEnvelope envelope,
    MediaRtpReorderConfig reorder, MediaRtpInputClockSession clock,
    std::unique_ptr<MediaRtpDepacketizer> depacketizer, MediaLineageAllocationScope allocation)
    : m_config(std::move(config)), m_envelope(std::move(envelope)),
      m_reorder(makeMediaLineageUnique<MediaRtpReorderBuffer>(allocation, reorder)),
      m_clock(std::move(clock)), m_depacketizer(std::move(depacketizer)), m_allocation(std::move(allocation)),
      // polymorphic_allocator::new_object injects the same resource into the
      // PMR deque constructor through uses_allocator construction.
      m_pending(makeMediaLineageUnique<std::pmr::deque<PendingItem>>(m_allocation)),
      m_pendingCapacity(2 * (reorder.windowPackets + 1))
{
    m_recent.reserve(reorder.windowPackets);
    m_retired.reserve(reorder.windowPackets);
}

bool MediaRtpInputProtocolSession::discardRetiredDuplicate(const MediaRtpPacket& packet) noexcept
{
    if (std::find(m_retired.begin(), m_retired.end(), PacketIdentity{packet}) == m_retired.end())
        return false;
    if (m_config.streamKind == MediaStreamKind::Video) ++m_videoAdmission.retiredDuplicates;
    return true;
}

::media::Result<bool> MediaRtpInputProtocolSession::confirmRestart(
    MediaRtpPacket& packet, std::int64_t observedAtNs)
{
    if (hasPending() || observedAtNs <= 0 || !packet.receivedAtNs || *packet.receivedAtNs <= 0)
        return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
            "RTP restart requires a timed packet and drained pending items"));
    // A valid packet interval (especially for audio) can exceed the jitter
    // budget. Bound membership probation by the planned sender timeout.
    auto confirmed = m_reorder->confirmRestart(packet,
        std::chrono::steady_clock::time_point(std::chrono::nanoseconds(observedAtNs)),
        std::chrono::nanoseconds(clockConfig().tracker.senderReportTimeoutNs));
    if (confirmed && m_config.streamKind == MediaStreamKind::Video) {
        ++m_videoAdmission.restartProbes;
        if (confirmed.value()) ++m_videoAdmission.confirmedRestarts;
    }
    return confirmed;
}

::media::Status MediaRtpInputProtocolSession::observeRtp(
    MediaRtpPacket packet, std::int64_t observedAtNs)
{
    if (observedAtNs <= 0 || !packet.receivedAtNs || *packet.receivedAtNs <= 0 || hasPending()) return ::media::Status::failure(
        ::media::ErrorInfo::invalidArgument(
            "RTP protocol observation requires a positive arrival time and drained pending items"));
    // An unnegotiated payload type cannot establish sender identity. Preserve
    // the reorder component's original PayloadTypeChanged discontinuity.
    const auto generationBefore = packet.payloadType == m_config.payloadType
        ? m_clock.observeMedia(packet.ssrc)
        : ::media::Result<std::uint64_t>::success(m_clock.generation());
    if (!generationBefore) return ::media::Status::failure(generationBefore.error());
    auto reordered = m_reorder->push(std::move(packet),
        std::chrono::steady_clock::time_point(std::chrono::nanoseconds(observedAtNs)));
    if (!reordered) return ::media::Status::failure(reordered.error());
    return enqueueReordered(std::move(reordered).value(), generationBefore.value());
}

::media::Status MediaRtpInputProtocolSession::expire(std::chrono::steady_clock::time_point now)
{
    if (hasPending()) return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
        "RTP protocol expiry requires drained pending items"));
    auto reordered = m_reorder->expire(now);
    if (!reordered) return ::media::Status::failure(reordered.error());
    return enqueueReordered(std::move(reordered).value(), m_clock.generation());
}

::media::Status MediaRtpInputProtocolSession::enqueueReordered(
    MediaRtpReorderResult reordered, std::uint64_t generationBefore)
try {
    if (reordered.packets.size() > m_pendingCapacity ||
        reordered.discontinuities.size() > m_pendingCapacity - reordered.packets.size())
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "RTP reorder result exceeds pending owner capacity"));
    MediaRtpReorderCursor cursor(reordered);
    while (const auto event = cursor.next()) {
        if (event->gap) m_pending->emplace_back(std::pair{*event->gap, generationBefore});
        else m_pending->emplace_back(std::move(*event->packet));
    }
    return ::media::Status::success();
} catch (const std::bad_alloc&) {
    return ::media::Status::failure(::media::ErrorInfo::allocationFailed("RTP pending owner allocation failed"));
}

bool MediaRtpInputProtocolSession::hasPending() const noexcept { return !m_pending->empty(); }
const MediaRtpInputProtocolSession::PendingItem& MediaRtpInputProtocolSession::pendingFront() const
{ return m_pending->front(); }
void MediaRtpInputProtocolSession::consumeFront()
{
    // Count once at ordered consumption, never on a preparation retry.
    const auto* packet = std::get_if<MediaRtpPacket>(&m_pending->front());
    if (packet) {
        if (m_historyCursor == m_recent.size()) m_recent.emplace_back(*packet);
        else m_recent[m_historyCursor] = PacketIdentity{*packet};
        if (++m_historyCursor == m_reorder->windowPackets()) m_historyCursor = 0;
    }
    if (packet && m_config.streamKind == MediaStreamKind::Video) {
        if (m_waitingForClockEvidence) ++m_videoAdmission.clockWaitPackets;
        else if (m_depacketizer->suppressesTimestamp(packet->timestamp)) {
            ++m_videoAdmission.suppressedPackets;
            if (packet->marker) ++m_videoAdmission.markersWithoutUnit;
        }
    }
    m_pending->pop_front();
}

bool MediaRtpInputProtocolSession::recoverVideoPacketLoss(const MediaRtpDiscontinuity& gap,
    const std::optional<MediaRtpClosedClockMember>& closed) noexcept
{
    if (m_config.streamKind != MediaStreamKind::Video ||
        gap.reason != MediaRtpDiscontinuityReason::SequenceGap || gap.firstMissingSequence == gap.resumedSequence)
        return false;
    // The tracker already owns a finite retirement for this exact member.
    // Even an out-of-window tail gap can only damage its remaining pictures.
    // Advancing the generation here would retire the same source twice.
    if (closed && closed->ingressGeneration == generation() && closed->ssrc == m_reorder->sourceSsrc()) {
        m_videoAdmission.closingGapPackets +=
            static_cast<std::uint16_t>(gap.resumedSequence - gap.firstMissingSequence);
    } else if (!m_reorder->isBoundedSequenceGap(gap)) {
        return false;
    }
    m_depacketizer->discontinuity(gap.reason);
    requireKeyframe();
    releasePayloadState();
    return true;
}

::media::Result<MediaRtpPreparedClockObservation> MediaRtpInputProtocolSession::prepareDiscontinuity(
    std::uint64_t generationBefore) const
{ return m_clock.prepareDiscontinuity(generationBefore); }

::media::Status MediaRtpInputProtocolSession::commitDiscontinuity(
    MediaRtpDiscontinuityReason reason, MediaRtpPreparedClockObservation prepared)
{
    if (auto status = m_clock.commitClockObservation(std::move(prepared)); !status) return status;
    m_damagedVideo = false;
    m_depacketizer->discontinuity(reason);
    requireKeyframe();
    releasePayloadState();
    return ::media::Status::success();
}

::media::Result<MediaRtpPacketPreparation> MediaRtpInputProtocolSession::preparePacket(
    const MediaRtpPacket& packet, std::size_t heldReservations) const
try {
    using Result = ::media::Result<MediaRtpPacketPreparation>;
    if (m_waitingForClockEvidence || m_depacketizer->suppressesTimestamp(packet.timestamp)) {
        return Result::success(MediaRtpPacketAllocationAction{true, false,
            MediaLineageVector<std::uint64_t>{MediaLineageAllocator<std::uint64_t>{m_allocation}}});
    }
    const auto codec = lowercaseAscii(m_config.codecName);
    MediaRtpPacketAllocationAction action{false,
        (codec == "h264" || codec == "hevc") && m_reservedAccessUnit &&
        m_reservedAccessUnit->timestamp != packet.timestamp,
        MediaLineageVector<std::uint64_t>{MediaLineageAllocator<std::uint64_t>{m_allocation}}};
    // A held AAC fragment still requires header, marker and continuity
    // validation before its existing reservation authorizes another push.
    if (codec == "aac") {
        const auto* aac = dynamic_cast<const MediaAacRtpDepacketizer*>(m_depacketizer.get());
        if (!aac) return Result::failure(::media::ErrorInfo::internalError(
            "AAC admission requires its AAC depacketizer owner"));
        auto prepared = aac->preparePacket(packet, heldReservations ? std::nullopt
            : std::optional<std::uint64_t>{m_envelope.maximumAccessUnitsPerPush});
        if (const auto* rejected = std::get_if<MediaRtpPacketRejection>(&prepared))
            return Result::success(*rejected);
        const auto& headers = std::get<MediaAacRtpPacketPlan>(prepared).headers;
        if (heldReservations) return Result::success(std::move(action));
        try {
            action.reserveBytes.reserve(headers.accessUnits.size());
            for (const auto& unit : headers.accessUnits) action.reserveBytes.push_back(unit.size);
        } catch (const std::bad_alloc&) {
            return Result::failure(::media::ErrorInfo::allocationFailed("RTP payload credit request"));
        }
        return Result::success(std::move(action));
    }
    if (heldReservations && !action.releaseExisting) return Result::success(std::move(action));
    try {
        if (codec == "opus") action.reserveBytes.push_back(packet.payload.size());
        else action.reserveBytes.push_back(m_envelope.maximumAccessUnitBytes);
    } catch (const std::bad_alloc&) {
        return Result::failure(::media::ErrorInfo::allocationFailed("RTP payload credit request"));
    }
    return Result::success(std::move(action));
} catch (const std::bad_alloc&) {
    return ::media::Result<MediaRtpPacketPreparation>::failure(
        ::media::ErrorInfo::allocationFailed("RTP payload request owner allocation failed"));
}

::media::Status MediaRtpInputProtocolSession::commitPacketRejection(
    const MediaRtpPacketRejection& rejection)
{
    auto* aac = dynamic_cast<MediaAacRtpDepacketizer*>(m_depacketizer.get());
    if (!aac) return ::media::Status::failure(::media::ErrorInfo::internalError(
        "Prepared AAC rejection requires its AAC depacketizer owner"));
    auto failure = aac->commitRejection(rejection);
    releasePayloadState();
    return failure;
}

::media::Result<MediaRtpPacketCompletion> MediaRtpInputProtocolSession::commitPacket(
    const MediaRtpPacket& packet, std::size_t admittedReservations)
try {
    using Result = ::media::Result<MediaRtpPacketCompletion>;
    if (!admittedReservations || m_waitingForClockEvidence)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "RTP depacketizer push requires admitted payload reservations"));
    if (!packet.receivedAtNs || *packet.receivedAtNs <= 0) {
        releasePayloadState();
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "RTP access unit requires the original datagram receive time"));
    }
    auto media = m_depacketizer->push(packet);
    if (!media) { releasePayloadState(); return Result::failure(media.error()); }
    const auto count = media.value().accessUnits.size();
    if (count > m_envelope.maximumAccessUnitsPerPush || (count && count != admittedReservations)) {
        releasePayloadState();
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "RTP depacketizer completion conflicts with its prepared payload reservation"));
    }
    // Reorder delivery is in sequence order, not arrival order. Track the
    // earliest original receive time only while this AU owns its reservation.
    auto firstReceivedAtNs = *packet.receivedAtNs;
    if (m_reservedAccessUnit && m_reservedAccessUnit->timestamp == packet.timestamp)
        firstReceivedAtNs = (std::min)(firstReceivedAtNs, m_reservedAccessUnit->firstReceivedAtNs);
    const bool video = m_config.streamKind == MediaStreamKind::Video;
    if (video) {
        if (media.value().hasVideoLoss()) requireKeyframe();
        observeVideoIntegrity(packet, media.value());
    }
    // Retire a damaged non-marker's lease immediately. The shared reorder
    // queue may already hold the next complete random-access picture.
    const bool release = count || packet.marker ||
        (video && m_depacketizer->assemblyState() == MediaRtpAssemblyState::Empty);
    if (release)
        releasePayloadState();
    else
        m_reservedAccessUnit = ReservedAccessUnit{packet.timestamp, firstReceivedAtNs};
    return Result::success({std::move(media).value(), release, firstReceivedAtNs});
} catch (const std::bad_alloc&) {
    releasePayloadState();
    return ::media::Result<MediaRtpPacketCompletion>::failure(
        ::media::ErrorInfo::allocationFailed("RTP completion owner allocation failed"));
}

void MediaRtpInputProtocolSession::observeVideoIntegrity(
    const MediaRtpPacket& packet, const MediaRtpDepacketizerResult& result)
{
    if (result.skippedLeadingPicture) {
        ++m_videoAdmission.skippedLeadingPictures;
        ++m_videoAdmission.markersWithoutUnit;
    }
    const bool damaged = result.hasVideoLoss();
    if (result.damage) ++m_videoAdmission.damagedUnits;
    if (result.abandonedTimestamp) ++m_videoAdmission.abandonedUnits;
    const bool first = damaged && !m_damagedVideo;
    m_damagedVideo = m_damagedVideo || damaged;
    if (!m_damagedVideo || !mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) return;
    const bool candidate = !result.accessUnits.empty() && result.accessUnits.front().packet &&
                           (result.accessUnits.front().packet->flags & AV_PKT_FLAG_KEY);
    if (!first && !candidate) return;
    const auto context = " codec=" + m_config.codecName +
        " generation=" + std::to_string(generation()) +
        " ssrc=" + std::to_string(packet.ssrc) +
        " pt=" + std::to_string(packet.payloadType) +
        " sequence=" + std::to_string(packet.sequenceNumber) +
        " timestamp=" + std::to_string(packet.timestamp) +
        " marker=" + std::to_string(packet.marker) +
        " payload_bytes=" + std::to_string(packet.payload.size());
    if (first) {
        std::string detail;
        if (result.abandonedTimestamp)
            detail += " missing_marker_timestamp=" + std::to_string(*result.abandonedTimestamp);
        if (result.damage) {
            detail += " reason=\"" + std::string(result.damage->reason) + "\"";
            if (const auto header = result.damage->header) {
                detail += " payload_offset=" + std::to_string(header->offset);
                // The parser knows the field width. A one-byte FU header can
                // be immediately followed by media, even on a damaged packet.
                if (header->offset < packet.payload.size()) {
                    const auto count = std::min(header->octets, packet.payload.size() - header->offset);
                    for (std::size_t i = 0; i < count; ++i)
                        detail += " octet" + std::to_string(i) + "=" +
                            std::to_string(packet.payload[header->offset + i]);
                }
            }
        }
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
            "rtp_video_integrity state=damaged" + context + detail);
    }
    if (candidate)
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
            "rtp_video_integrity state=random_access" + context +
            " damaged_units=" + std::to_string(m_videoAdmission.damagedUnits) +
            " abandoned_units=" + std::to_string(m_videoAdmission.abandonedUnits));
}

MediaRtpAccessUnitAdmission MediaRtpInputProtocolSession::admitAccessUnit(bool keyFrame) noexcept
{
    if (m_waitingForKeyFrame && !keyFrame) {
        ++m_videoAdmission.keyframeWaitUnits;
        return {false, false};
    }
    if (m_config.streamKind == MediaStreamKind::Video) {
        ++m_videoAdmission.admittedUnits;
        if (m_damagedVideo && keyFrame) {
            ++m_videoAdmission.recoveries;
            m_damagedVideo = false;
        }
    }
    const bool recovered = m_waitingForKeyFrame;
    m_waitingForKeyFrame = false;
    return {true, recovered};
}

void MediaRtpInputProtocolSession::releasePayloadState() noexcept
{ m_reservedAccessUnit.reset(); }
void MediaRtpInputProtocolSession::requireKeyframe() noexcept
{ m_waitingForKeyFrame = *m_config.waitForKeyFrameAfterLoss; }
void MediaRtpInputProtocolSession::resetAssembly(MediaRtpAssemblyReset cause) noexcept
{
    m_reorder->reset();
    m_pending->clear();
    m_damagedVideo = false;
    m_depacketizer->discontinuity(cause);
    releasePayloadState();
}

::media::Result<MediaRtpPreparedClockObservation> MediaRtpInputProtocolSession::prepareRtcp(
    std::span<const std::uint8_t> bytes, std::int64_t observedAtNs, std::int64_t evaluationAtNs,
    MediaRtpByeHandling byeHandling) const
{
    return m_clock.prepareRtcp(bytes, observedAtNs, evaluationAtNs, byeHandling);
}

::media::Result<MediaRtpPreparedClockObservation> MediaRtpInputProtocolSession::prepareEvidence(std::int64_t now) const
{ return m_clock.prepareEvidence(now); }

::media::Result<MediaRtpPreparedClockObservation> MediaRtpInputProtocolSession::prepareClockTransition(std::int64_t now) const
{ return m_clock.prepareClockTransition(now); }

::media::Result<MediaRtpPreparedClockObservation> MediaRtpInputProtocolSession::prepareMemberRetirement(
    std::uint64_t expectedIngressGeneration, std::uint32_t expectedSsrc,
    MediaRtpSourceUnavailableReason reason, std::int64_t observedAtNs) const
{ return m_clock.prepareMemberRetirement(expectedIngressGeneration, expectedSsrc, reason, observedAtNs); }

::media::Status MediaRtpInputProtocolSession::commitClockObservation(MediaRtpPreparedClockObservation&& prepared)
{
    const bool invalidated = prepared.tracker.invalidated || prepared.retireAssembly;
    const bool evidence = prepared.publishesEvidence();
    const bool newMember = prepared.memberRetired;
    if (auto status = m_clock.commitClockObservation(std::move(prepared)); !status) return status;
    if (newMember) {
        // A confirmed restart does not prevent old packets arriving later.
        // Rotate only at committed retirement, never on a gap or a retry.
        m_retired.swap(m_recent);
        m_recent.clear();
        m_historyCursor = 0;
    }
    if (invalidated) {
        // Only an ordered retirement has fenced the old member. Assemble
        // its successor like initial input. The bounded clock binder still
        // requires matching SSRC, generation and calibration before release.
        m_waitingForClockEvidence = !newMember;
        requireKeyframe();
        resetAssembly(newMember ? MediaRtpAssemblyReset{MediaRtpMemberStart{}}
                                : MediaRtpAssemblyReset{MediaRtpDiscontinuityReason::SequenceGap});
    } else if (evidence) m_waitingForClockEvidence = false;
    return ::media::Status::success();
}

::media::Result<int> MediaRtpInputProtocolSession::receiveTimeoutMs(
    std::chrono::steady_clock::time_point reorderNow, std::int64_t clockNowNs,
    int plannedMaximumMs, const std::optional<MediaRtpClosedClockMember>& closed) const
{
    if (clockNowNs < 0 || plannedMaximumMs <= 0 ||
        (closed && (closed->captureCutoffNs <= 0 || closed->ingressGeneration != generation())))
        return ::media::Result<int>::failure(::media::ErrorInfo::invalidArgument(
            "RTP receive timeout requires a matching finite clock observation domain"));
    if (const auto deadline = hasPending() ? std::nullopt : m_reorder->nextDeadline()) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(*deadline - reorderNow);
        plannedMaximumMs = std::min(plannedMaximumMs,
            remaining.count() > 0 ? static_cast<int>(remaining.count()) : 1);
    }
    const auto deadline = m_clock.nextDeadlineNs();
    // Aging transitions occur strictly after their deadline. Equality with
    // the finite capture cutoff cannot produce a transition either.
    if (closed && deadline && *deadline >= closed->captureCutoffNs)
        return ::media::Result<int>::success(plannedMaximumMs);
    return m_clock.receiveTimeoutMs(closed ? closed->evaluationTime(clockNowNs) : clockNowNs, plannedMaximumMs);
}
std::optional<std::int64_t> MediaRtpInputProtocolSession::nextClockDeadlineNs() const noexcept
{ return m_clock.nextDeadlineNs(); }

std::optional<std::int64_t> MediaRtpInputProtocolSession::nextReorderDeadlineNs() const noexcept
{
    const auto deadline = hasPending() ? std::nullopt : m_reorder->nextDeadline();
    return deadline ? std::optional(std::chrono::duration_cast<std::chrono::nanoseconds>(
        deadline->time_since_epoch()).count()) : std::nullopt;
}

::media::Status MediaRtpInputProtocolSession::selectPendingSource(std::uint32_t ssrc)
{ return m_clock.selectPendingSource(ssrc); }

std::uint64_t MediaRtpInputProtocolSession::generation() const noexcept { return m_clock.generation(); }
std::optional<std::uint32_t> MediaRtpInputProtocolSession::sourceSsrc() const noexcept
{ return m_reorder->sourceSsrc(); }
MediaRtpInputDrainSnapshot MediaRtpInputProtocolSession::drainSnapshot() const noexcept
{
    return {m_reorder->bufferedPackets(), m_pending->size(), m_depacketizer->assemblyState()};
}
const MediaRtpInputClockSessionConfig& MediaRtpInputProtocolSession::clockConfig() const noexcept
{ return m_clock.config(); }

} // namespace media::ffmpeg::graph
