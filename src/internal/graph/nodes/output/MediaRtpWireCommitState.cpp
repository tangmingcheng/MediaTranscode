#include "internal/graph/nodes/output/MediaRtpWireCommitState.h"

#include "internal/graph/runtime/threading/MediaNodeWakeup.h"
#include "internal/graph/protocol/rtp/MediaRtcpSenderReportGenerator.h"

#include <limits>
#include <utility>

namespace media::ffmpeg::graph {
constexpr std::uint64_t MaximumProtocolCounter =
    (std::numeric_limits<std::uint64_t>::max)();

MediaRtpWireProtocolState::MediaRtpWireProtocolState(
    MediaRtpWireDatagramMaterializerConfig config, MediaRtpProtocolStoragePermit permit)
    : storagePermit(std::move(permit)), generation(config.generation),
      rtpEndpointId(config.rtpEndpointId),
      rtcpEndpointId(config.rtcpEndpointId),
      rtpDeadline(config.rtpDeadline),
      rtcpDeadline(config.rtcpDeadline),
      globalSequence(std::move(config.globalSequence)),
      identity(config.identity),
      clockMapper(config.clockMapper),
      ntpEpoch(config.ntpEpoch),
      senderReportSchedule(std::move(config.senderReportSchedule)),
      projectedSenderReportSchedule(senderReportSchedule),
      cname(std::move(config.cname)),
      nextRtpSequence(config.initialRtpSequence),
      packetCount(config.initialPacketCount),
      octetCount(config.initialOctetCount),
      projectedNextRtpSequence(config.initialRtpSequence),
      projectedPacketCount(config.initialPacketCount),
      projectedOctetCount(config.initialOctetCount),
      maximumDatagramBytes(config.maximumDatagramBytes),
      maximumOutstandingDatagrams(storagePermit.capacity()),
      batchPlan(config.batchPlan),
      reservationWakeup(std::move(config.reservationWakeup)),
      reservations(storagePermit.capacity(), storagePermit.resource()),
      participated(config.previouslyParticipated), reportHistory(config.reportHistory)
{
}

::media::Result<std::size_t> MediaRtpWireProtocolState::reservationStorageFootprint(std::uint64_t capacity)
{
    auto geometry = reservationStorageGeometry(capacity);
    if (!geometry) return ::media::Result<std::size_t>::failure(geometry.error());
    return MediaNetworkMemoryResource::allocationFootprint(geometry.value().bytes, geometry.value().alignment);
}

::media::Result<MediaSharedAllocationGeometry>
MediaRtpWireProtocolState::reservationStorageGeometry(std::uint64_t capacity)
{
    using Result = ::media::Result<MediaSharedAllocationGeometry>;
    if (!capacity || capacity > (std::numeric_limits<std::size_t>::max)() / sizeof(ReservationRecord))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "RTP reservation storage requires addressable positive capacity"));
    return Result::success({static_cast<std::size_t>(capacity),
        static_cast<std::size_t>(capacity) * sizeof(ReservationRecord), alignof(ReservationRecord)});
}

bool MediaRtpWireProtocolState::canAdmitReservation(
    std::size_t datagrams) const noexcept
{
    if (datagrams == 0) return false;
    return outstandingDatagrams <= maximumOutstandingDatagrams &&
           datagrams <= maximumOutstandingDatagrams - outstandingDatagrams;
}

::media::Result<MediaSharedAllocationGeometry> MediaRtpWireCommitTransaction::allocationGeometry()
{
    return MediaDatagramCommitTransaction::allocationGeometry<MediaRtpWireCommitTransaction>();
}

MediaRtpWireCommitTransaction::MediaRtpWireCommitTransaction(
    std::shared_ptr<MediaRtpWireProtocolState> state,
    std::uint64_t reservationIdentity,
    MediaWireGlobalSequenceReservation globalReservation,
    MediaFixedCapacityStorage<MediaRtpWireCommitAction> actions,
    std::optional<MediaProtocolDatagramCommitTransaction>
        protocolCommit) noexcept
    : m_state(std::move(state)),
      m_reservationIdentity(reservationIdentity),
      m_globalReservation(std::move(globalReservation)),
      m_actions(std::move(actions)),
      m_protocolCommit(std::move(protocolCommit))
{
}

MediaRtpWireCommitTransaction::~MediaRtpWireCommitTransaction() noexcept
{
    if (m_state && m_nextAction != m_actions.size()) {
        std::lock_guard lock(m_state->mutex);
        m_state->reservationAbandoned = true;
    }
}

::media::Result<std::uint64_t>
MediaRtpWireCommitTransaction::sequence(std::size_t index) const noexcept
{
    return m_globalReservation.sequence(index);
}

::media::Status MediaRtpWireCommitTransaction::markScheduledPrefix(
    std::size_t begin,
    std::size_t count,
    MediaRunningTime now) noexcept
{
    if (begin > m_actions.size() || count > m_actions.size() - begin) {
        return poison(::media::ErrorInfo::internalError(
            "RTP wire schedule prefix is outside its transaction"));
    }
    auto marked = m_globalReservation.markScheduled(begin, count, now);
    return marked ? marked : poison(marked.error());
}

::media::Status MediaRtpWireCommitTransaction::prepareSubmit(
    std::size_t index, std::span<std::uint8_t> bytes) noexcept
{
    if (index != m_nextAction || index >= m_actions.size())
        return poison(::media::ErrorInfo::internalError("RTP wire submit is outside its active prefix"));
    if (m_actions[index].kind == MediaRtpWireCommitActionKind::Media)
        return ::media::Status::success();
    std::lock_guard lock(m_state->mutex);
    return MediaRtcpSenderReportGenerator::finalizeReport(bytes, m_state->packetCount,
        m_state->octetCount, m_state->reportHistory.isSender(m_state->packetCount),
        m_actions[index].kind == MediaRtpWireCommitActionKind::TerminalReport);
}

::media::Status MediaRtpWireCommitTransaction::resolvePrefix(
    std::size_t begin,
    std::size_t count,
    MediaRunningTime resolvedAt, const MediaDatagramSubmittedService* submitted) noexcept
{
    if (!m_state) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "RTP wire commit transaction is inactive"));
    }
    std::unique_lock lock(m_state->mutex);
    if (begin != m_nextAction || count == 0 ||
        begin > m_actions.size() || count > m_actions.size() - begin ||
        m_state->poisoned || m_state->reservationAbandoned || m_state->reservations.empty() ||
        m_state->reservations.front().identity != m_reservationIdentity ||
        m_state->reservations.front().actionCount != m_actions.size() ||
        m_state->reservations.front().committed != begin) {
        return poisonLocked(::media::ErrorInfo::internalError(
            "RTP wire commit prefix is stale, reordered, or inactive"));
    }
    std::size_t protocolEntries = 0;
    auto history = m_state->reportHistory;
    auto packetCount = m_state->packetCount;
    auto octetCount = m_state->octetCount;
    auto nextRtpSequence = m_state->nextRtpSequence;
    auto lastTimestamp = m_state->lastCommittedTimestamp;
    auto terminalCommitted = m_state->terminalCommitted;
    for (std::size_t index = begin; index < begin + count; ++index) {
        const auto& action = m_actions[index];
        if (action.consumesProtocolEntry) {
            if (action.kind != MediaRtpWireCommitActionKind::Media ||
                protocolEntries == (std::numeric_limits<std::size_t>::max)()) {
                return poisonLocked(::media::ErrorInfo::internalError(
                    "RTP wire protocol entry mapping is invalid"));
            }
            ++protocolEntries;
        }
        switch (action.kind) {
        case MediaRtpWireCommitActionKind::SenderReport:
            if (!action.reportToken || action.timestamp ||
                action.payloadOctets != 0 || action.consumesProtocolEntry) {
                return poisonLocked(::media::ErrorInfo::internalError(
                    "RTP wire Sender Report action differs from its reservation"));
            }
            if (submitted) history.reportSent(packetCount);
            break;
        case MediaRtpWireCommitActionKind::Media:
            if (action.reportToken || !action.timestamp ||
                action.payloadOctets == 0 || packetCount == MaximumProtocolCounter ||
                action.payloadOctets > MaximumProtocolCounter - octetCount) {
                return poisonLocked(::media::ErrorInfo::internalError(
                    "RTP wire media prefix differs from its prepared counters"));
            }
            ++nextRtpSequence;
            if (submitted) {
                ++packetCount;
                octetCount += action.payloadOctets;
                lastTimestamp = *action.timestamp;
            }
            break;
        case MediaRtpWireCommitActionKind::TerminalReport:
            if (action.reportToken || action.timestamp ||
                action.payloadOctets != 0 || action.consumesProtocolEntry ||
                terminalCommitted) {
                return poisonLocked(::media::ErrorInfo::internalError(
                    "RTP terminal report action differs from its reservation"));
            }
            terminalCommitted = submitted != nullptr;
            break;
        }
    }
    if (protocolEntries != 0) {
        if (!m_protocolCommit || !m_protocolCommit->valid() ||
            protocolEntries >
                m_protocolCommit->size() - m_protocolCommit->resolved()) {
            return poisonLocked(::media::ErrorInfo::internalError(
                "RTP wire media prefix lacks its protocol transaction range"));
        }
    }
    auto globalCommitted = m_globalReservation.resolve(begin, count, resolvedAt, submitted);
    if (!globalCommitted) return poisonLocked(globalCommitted.error());
    if (protocolEntries != 0) {
        auto protocolCommitted =
            m_protocolCommit->resolveNextPrefix(protocolEntries, submitted != nullptr);
        if (!protocolCommitted) return poisonLocked(protocolCommitted.error());
    }
    for (std::size_t index = begin; index < begin + count; ++index) {
        const auto& action = m_actions[index];
        if (action.kind == MediaRtpWireCommitActionKind::SenderReport) {
            auto committed = m_state->senderReportSchedule.commit(
                *action.reportToken);
            if (!committed) return poisonLocked(committed.error());
        }
    }
    m_state->nextRtpSequence = nextRtpSequence;
    m_state->reportHistory = history;
    m_state->packetCount = packetCount;
    m_state->octetCount = octetCount;
    m_state->lastCommittedTimestamp = lastTimestamp;
    if (submitted) m_state->participated = true;
    m_state->terminalCommitted = terminalCommitted;
    m_nextAction += count;
    m_state->reservations.front().committed += count;
    std::shared_ptr<MediaNodeWakeup> reservationWakeup;
    if (m_nextAction == m_actions.size()) {
        if (m_protocolCommit && m_protocolCommit->valid()) {
            return poisonLocked(::media::ErrorInfo::internalError(
                "RTP wire transaction completed before its nested protocol transaction"));
        }
        m_state->outstandingDatagrams -= m_actions.size();
        m_state->reservations.pop_front();
        if (m_state->blockedReservationDatagrams &&
            m_state->canAdmitReservation(
                *m_state->blockedReservationDatagrams)) {
            m_state->blockedReservationDatagrams.reset();
            reservationWakeup = m_state->reservationWakeup.lock();
        }
    }
    if (m_state->awaitingParticipation &&
        (m_state->participated || m_state->outstandingDatagrams == 0)) {
        m_state->awaitingParticipation = false;
        reservationWakeup = m_state->reservationWakeup.lock();
    }
    lock.unlock();
    if (reservationWakeup) reservationWakeup->notify();
    return ::media::Status::success();
}

::media::Status MediaRtpWireCommitTransaction::poison(
    ::media::ErrorInfo error) noexcept
{
    if (!m_state) return ::media::Status::failure(std::move(error));
    std::lock_guard lock(m_state->mutex);
    return poisonLocked(std::move(error));
}

::media::Status MediaRtpWireCommitTransaction::poisonLocked(
    ::media::ErrorInfo error) noexcept
{
    m_state->poisoned = true;
    return ::media::Status::failure(std::move(error));
}

} // namespace media::ffmpeg::graph
