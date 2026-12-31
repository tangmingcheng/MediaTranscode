#include "internal/graph/nodes/input/RawRtpInputNode.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"
#include "internal/graph/runtime/context/MediaGraphExecutionContext.h"
#include "internal/graph/protocol/rtp/MediaRtpPacketParser.h"
#include "internal/graph/protocol/rtp/MediaRtcpCompoundParser.h"
#include "internal/graph/time/MediaSteadyClock.h"
#include <algorithm>
#include <chrono>
#include <limits>
#include <string>

namespace media::ffmpeg::graph {
::media::Result<MediaOutputCommitReservation> RawRtpInputNode::reserveOutputCommit(
    const MediaBufferRef& buffer) const
{
    using Result = ::media::Result<MediaOutputCommitReservation>;
    auto generation = mediaEndGeneration(buffer);
    if (!generation) return Result::failure(generation.error());
    if (!generation.value()) return FFmpegNodeRuntime::reserveOutputCommit(buffer);
    if ((!m_preparedSource && !sharedRtpDrainEnabled()) || !m_syncGroup || !m_ingressBinding || !m_generationEnded)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Raw RTP generation end requires its prepared source lifecycle owner"));
    auto authority = m_syncGroup->reserveGenerationArbitration();
    if (!authority) return Result::failure(authority.error());
    auto disposition = classifyMediaAvGenerationEvidence(authority.value().reacquisition(),
        authority.value().epoch(), *generation.value());
    if (!disposition) return Result::failure(disposition.error());
    if (disposition.value() == MediaAvGenerationEvidenceDisposition::Retired)
        return Result::failure(::media::ErrorInfo::cancelled("Raw RTP retires obsolete generation end"));
    const auto closing = m_syncGroup->sourceDrainSnapshot();
    if (disposition.value() != MediaAvGenerationEvidenceDisposition::Target ||
        !authority.value().epoch().outputPermitted || !closing ||
        closing->request.playbackGeneration != *generation.value())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Raw RTP generation end requires its published closing generation"));
    const auto* member = m_config.streamKind == MediaStreamKind::Video ? &closing->video :
        m_config.streamKind == MediaStreamKind::Audio && closing->audio ? &*closing->audio : nullptr;
    if (!member || !member->acceptedFrontier)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Raw RTP generation end precedes its member input frontier"));
    return Result::success(MediaOutputCommitReservation::hold(
        std::move(authority).value().retainPublicationAuthority()));
}
bool RawRtpInputNode::orderedRtpDrainEnabled() const noexcept
{
    return m_decoderFrameTicks || sharedRtpDrainEnabled();
}

bool RawRtpInputNode::sharedRtpDrainEnabled() const noexcept
{
    return !m_preparedSource && m_syncGroup &&
        m_syncGroup->plan().domainRole == MediaAvSyncDomainRole::SharedSourceOutput &&
        m_syncGroup->plan().members == MediaTranscodeStreamSet::AudioVideo &&
        m_syncGroup->plan().projectMpegTsOutput.has_value();
}

// Separate receive workers may publish a new sender before the old BYE.
// Keep the candidate out of the active clock and reorder state. The existing
// prepared suffix owns its packets until a verified retirement releases them.
::media::Status RawRtpInputNode::retainBeforeDeparture(std::uint32_t source, std::uint32_t successor, std::optional<std::uint16_t> sequence,
    const MediaRtpIngressBatchEntry& entry, const MediaPreparedRtpDatagramOwner* replay)
{
    const auto generation = m_protocol->generation();
    if (!m_preparedReceiver || generation == (std::numeric_limits<std::uint64_t>::max)() ||
        m_plannedReorderDelayNs <= 0 ||
        entry.observedAtNanoseconds > (std::numeric_limits<std::int64_t>::max)() - m_plannedReorderDelayNs)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Invalid RTP departure wait bounds"));
    // RFC 3550 A.1: a single foreign RTP packet cannot claim a sender.
    std::optional<std::int64_t> confirmed;
    if (sequence && (!m_departureWait || !m_departureWait->confirmed || m_closingSuccessorSsrc != successor)) {
        auto pair = m_preparedReceiver->observeCandidateSequence(generation + 1, successor, *sequence,
            entry.observedAtNanoseconds, replay);
        if (!pair) return ::media::Status::failure(pair.error());
        confirmed = pair.value();
    }
    if (confirmed && m_closingSuccessorSsrc && *m_closingSuccessorSsrc != successor)
        return ::media::Status::failure(::media::ErrorInfo::unsupported("Multiple confirmed RTP successors"));
    std::optional<MediaPreparedRawRtpReplayDatagram> owner;
    if (replay) owner.emplace(MediaPreparedRawRtpReplayDatagram{*replay, entry.observedAtNanoseconds});
    auto status = m_preparedReceiver->retainSuccessorDatagram(generation + 1, entry, owner ? &*owner : nullptr);
    if (!status) return status;
    if (confirmed) m_closingSuccessorSsrc = successor;
    if (m_departureWait) {
        // A stray sender must neither start nor renew the confirmed sender's deadline.
        if (confirmed && !m_departureWait->confirmed) {
            m_departureWait->deadlineNs = *confirmed + m_plannedReorderDelayNs;
            m_departureWait->confirmed = true;
        }
    } else {
        m_departureWait.emplace(DepartureWait{generation, source, entry.observedAtNanoseconds + m_plannedReorderDelayNs, confirmed.has_value()});
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
            "rtp_source_drain stage=await_departure ssrc=" + std::to_string(source) +
            " successor=" + std::to_string(successor) + " observed_ns=" + std::to_string(entry.observedAtNanoseconds));
    }
    return ::media::Status::success();
}

std::optional<std::int64_t> RawRtpInputNode::candidateDeadline() const noexcept
{
    return m_departureWait ? std::optional{m_departureWait->deadlineNs} : m_successorDeadline;
}

::media::Status RawRtpInputNode::checkDepartureWait(std::int64_t atNs, bool idle)
{
    const auto deadline = candidateDeadline();
    if (!deadline || atNs < *deadline) return ::media::Status::success();
    if (idle) {
        auto boundary = m_preparedReceiver->captureExclusiveBeforeNs(std::nullopt);
        if (!boundary) return ::media::Status::failure(boundary.error());
        if (!boundary.value() || *boundary.value() < *deadline) return ::media::Status::success();
        atNs = (std::min)(atNs, *boundary.value());
    }
    if (m_departureWait && (m_departureWait->confirmed ||
        m_departureWait->generation != m_protocol->generation() ||
        m_departureWait->source != m_protocol->sourceSsrc()))
        return ::media::Status::failure(::media::ErrorInfo::unsupported(
            "RTP source identity changed; shared playback session requires replanning"));
    const auto key = m_departureWait ? m_departureWait->generation + 1 : m_protocol->generation();
    auto expired = m_preparedReceiver->expireCandidates(key, atNs - m_plannedReorderDelayNs);
    if (!expired) return ::media::Status::failure(expired.error());
    m_discardedCandidateDatagrams += expired.value().discarded;
    m_closingSuccessorSsrc.reset();
    if (const auto next = expired.value().oldestRemainingNs) {
        if (*next > (std::numeric_limits<std::int64_t>::max)() - m_plannedReorderDelayNs)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument("RTP candidate expiry overflow"));
        if (m_departureWait) m_departureWait->deadlineNs = *next + m_plannedReorderDelayNs;
        else m_successorDeadline = *next + m_plannedReorderDelayNs;
    } else {
        m_departureWait.reset();
        m_successorDeadline.reset();
    }
    return ::media::Status::success();
}

::media::Result<bool> RawRtpInputNode::beginRtpDeparture(const MediaRtpSenderDeparture& departure)
{
    using Result = ::media::Result<bool>;
    if (!m_decoderFrameTicks)
        return m_syncGroup->beginSharedRtpDeparture(m_config.streamKind, departure);
    if (m_decoderDrain) {
        const auto& member = m_decoderDrain->member;
        if (member.ingressGeneration != departure.ingressGeneration || member.ssrc != departure.ssrc)
            return Result::failure(::media::ErrorInfo::invalidArgument("RTP departure changed its closing member"));
        return Result::success(true); // A repeated BYE cannot extend the original cutoff.
    }
    if (departure.ingressGeneration == (std::numeric_limits<std::uint64_t>::max)())
        return Result::failure(::media::ErrorInfo::invalidArgument("RTP ingress generation exhausted"));
    auto member = makeMediaAvSourceDrainMember(departure.ingressGeneration, departure.ssrc,
        MediaAvSourceCloseReason::SenderLeft, departure.observedAtNs, m_plannedReorderDelayNs);
    if (!member) return Result::failure(member.error());
    // The prepared ring uses a nonzero key. The first RTP generation is zero.
    if (m_departureWait && (departure.ingressGeneration != m_departureWait->generation ||
        departure.ssrc != m_departureWait->source || departure.observedAtNs >= m_departureWait->deadlineNs))
        return Result::failure(::media::ErrorInfo::unsupported("RTP departure does not match pending handover"));
    m_decoderDrain.emplace(DecoderDrain{member.value(), departure.ingressGeneration + 1});
    m_departureWait.reset();
    return Result::success(true);
}

::media::Status RawRtpInputNode::retireMember(
    MediaGraphExecutionContext& context, const MediaAvSourceDrainMember& member)
{
    auto retirement = m_protocol->prepareMemberRetirement(member.ingressGeneration, member.ssrc,
        member.reason == MediaAvSourceCloseReason::SenderLeft ? MediaRtpSourceUnavailableReason::SenderLeft
            : MediaRtpSourceUnavailableReason::GroupClosed, member.observedAtNs);
    if (!retirement) return ::media::Status::failure(retirement.error());
    auto status = publishClockObservation(context, std::move(retirement).value(), mediaSteadyClockNowNs(), nullptr);
    if (status) {
        if (m_decoderFrameTicks) m_retiredBeforeDrain = m_retiredSsrc;
        m_retiredSsrc = member.ssrc;
        m_retiredCutoffNs = member.closeDeadlineNs;
        m_awaitingSuccessor = true;
    }
    return status;
}

::media::Status RawRtpInputNode::filterCandidates(std::uint64_t key, std::uint32_t previous)
{
    auto discarded = m_preparedReceiver->discardSuccessorDatagrams(key, previous, m_closingSuccessorSsrc);
    if (!discarded) return ::media::Status::failure(discarded.error());
    m_discardedCandidateDatagrams += discarded.value();
    return ::media::Status::success();
}

::media::Status RawRtpInputNode::retainProbationDatagram(const MediaRtpIngressBatchEntry& entry,
    const MediaPreparedRawRtpReplayDatagram* replay)
{
    if (entry.observedAtNanoseconds > (std::numeric_limits<std::int64_t>::max)() - m_plannedReorderDelayNs)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("RTP probation deadline overflow"));
    auto status = m_preparedReceiver->retainSuccessorDatagram(m_protocol->generation(), entry, replay);
    if (status && !m_successorDeadline)
        m_successorDeadline = entry.observedAtNanoseconds + m_plannedReorderDelayNs;
    return status;
}

::media::Status RawRtpInputNode::releaseSuccessor(std::uint64_t retentionKey)
{
    // The closing member already consumed its part of every compound
    // before the exclusive cutoff. Only a distinct successor can still
    // own evidence in that prefix. A repeated BYE cannot move the cutoff.
    if (m_successorDeadline && m_retiredSsrc && m_closingSuccessorSsrc == m_retiredSsrc) {
        auto expired = m_preparedReceiver->expireCandidates(retentionKey, m_retiredCutoffNs - 1);
        if (!expired) return ::media::Status::failure(expired.error());
        m_discardedCandidateDatagrams += expired.value().discarded;
    }
    m_successorDeadline.reset();
    // With no confirmed sender yet, replay the whole suffix through probation.
    // An IDR fragment just before the cutoff may be confirmed after retirement.
    if (m_decoderFrameTicks && m_retiredSsrc && m_closingSuccessorSsrc) {
        if (auto status = filterCandidates(retentionKey, *m_retiredSsrc); !status) return status;
    }
    if (m_closingSuccessorSsrc) {
        if (auto status = m_protocol->selectPendingSource(*m_closingSuccessorSsrc); !status) return status;
    }
    return m_preparedReceiver->releaseSuccessorDatagrams(retentionKey);
}

::media::Result<RawRtpInputNode::IngressDisposition> RawRtpInputNode::prepareIngress(
    MediaGraphExecutionContext& context, const MediaRtpIngressBatchEntry& entry,
    const MediaPreparedRawRtpReplayDatagram* replay)
{
    using Result = ::media::Result<IngressDisposition>;
    if (!orderedRtpDrainEnabled())
        return Result::success(IngressDisposition::Process);
    if (auto status = checkDepartureWait(entry.observedAtNanoseconds, false); !status)
        return Result::failure(status.error());
    // Only reorder scheduling uses the replay epoch. Membership and the
    // close deadline always refer to the datagram's original observation.
    const auto throughNs = replay ? replay->observedAtNs : entry.observedAtNanoseconds;
    if (auto status = advanceRtpTimers(context, throughNs, entry.channel); !status)
        return Result::failure(status.error());
    if (!m_events.empty() || m_protocol->hasPending())
        return Result::success(IngressDisposition::Retry);
    // A committed SR+BYE replay must not claim a successor slot. Bare
    // BYEs can legitimately recur and never populate this cache.
    // A retained mixed compound gets its original observation once for the
    // successor. A later wire copy is still a duplicate of the departure.
    if (entry.channel == MediaRtpUdpChannel::Rtcp && !m_reportedDeparture.empty() &&
        !(replay && entry.observedAtNanoseconds == m_reportedDepartureObservedNs) &&
        std::ranges::equal(entry.bytes, std::as_bytes(std::span{m_reportedDeparture}))) {
        ++m_duplicateDepartures;
        return Result::success(IngressDisposition::Consumed);
    }
    if (!m_preparedReceiver) return Result::failure(::media::ErrorInfo::notInitialized(
        "RTP successor retention requires its bounded capture receiver"));
    if (m_decoderFrameTicks) {
        if (m_departureWait && entry.channel == MediaRtpUdpChannel::Rtcp) {
            const auto& wait = *m_departureWait;
            return routeClosingIngress(entry, replay, {wait.generation, wait.source, wait.deadlineNs},
                wait.generation + 1);
        }
        if (!m_decoderDrain) {
            const auto source = m_protocol->sourceSsrc();
            if (!m_replanOnIdentityChange || (m_awaitingSuccessor ? m_closingSuccessorSsrc.has_value() : !source) ||
                entry.channel != MediaRtpUdpChannel::Rtcp)
                return Result::success(IngressDisposition::Process);
            // Separate sockets can deliver a successor SR before its first RTP.
            // No member is closing yet, so only a foreign SR can open probation.
            const auto& config = m_protocol->clockConfig();
            const auto bytes = std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(entry.bytes.data()), entry.bytes.size());
            auto compound = MediaRtcpCompoundParser::parse(bytes, {config.compositionMode, config.tracker.requireCname});
            if (!compound) return Result::failure(compound.error());
            for (const auto packet : compound.value()) {
                if (!packet.senderReport) continue;
                const auto sender = packet.senderReport->ssrc;
                if (m_awaitingSuccessor) {
                    // A restart may reuse the retired SSRC. Stage its standalone
                    // reports in capture order with any earlier mixed compound.
                    auto status = retainProbationDatagram(entry, replay);
                    if (!status) return Result::failure(status.error());
                    return Result::success(IngressDisposition::Consumed);
                }
                if (sender == source || sender == m_retiredSsrc || sender == m_retiredBeforeDrain) continue;
                auto retained = retainBeforeDeparture(*source, sender, std::nullopt, entry,
                    replay ? &replay->storage : nullptr);
                if (!retained) return Result::failure(retained.error());
                break;
            }
            // The current member still owns its part of a mixed compound.
            return Result::success(IngressDisposition::Process);
        }
        const auto& member = m_decoderDrain->member;
        return routeClosingIngress(entry, replay, {member.ingressGeneration, member.ssrc, member.closeDeadlineNs},
            m_decoderDrain->retentionKey);
    }
    auto authority = m_syncGroup->reserveGenerationArbitration();
    if (!authority) return Result::failure(authority.error());
    const auto drain = m_syncGroup->sourceDrainSnapshot();
    if (!drain) return Result::success(IngressDisposition::Process);
    auto disposition = classifyMediaAvGenerationEvidence(authority.value().reacquisition(),
        authority.value().epoch(), drain->request.playbackGeneration);
    if (!disposition) return Result::failure(disposition.error());
    if (disposition.value() != MediaAvGenerationEvidenceDisposition::Target || !authority.value().epoch().outputPermitted)
        return Result::failure(::media::ErrorInfo::wouldBlock("RTP closing successor awaits generation purge"));
    const auto& member = m_config.streamKind == MediaStreamKind::Video ? drain->request.video : *drain->request.audio;
    return routeClosingIngress(entry, replay, {member.ingressGeneration, member.ssrc, member.closeDeadlineNs},
        drain->request.playbackGeneration);
}

::media::Result<RawRtpInputNode::IngressDisposition> RawRtpInputNode::routeClosingIngress(
    const MediaRtpIngressBatchEntry& entry, const MediaPreparedRawRtpReplayDatagram* replay,
    const MediaRtpClosedClockMember& member, std::uint64_t retentionKey)
{
    using Result = ::media::Result<IngressDisposition>;
    if (m_protocol->generation() != member.ingressGeneration)
        return Result::failure(::media::ErrorInfo::invalidArgument("RTP successor changed closing protocol member"));
    bool retain = entry.observedAtNanoseconds >= member.captureCutoffNs;
    bool processCurrent = false;
    auto successor = m_closingSuccessorSsrc;
    const auto selectSender = [&](std::uint32_t ssrc) -> ::media::Status {
        if (ssrc == member.ssrc) return ::media::Status::success();
        if (successor && *successor != ssrc)
            return ::media::Status::failure(::media::ErrorInfo::unsupported(
                "RTP closing has multiple successor senders in a single-source session"));
        successor = ssrc;
        return ::media::Status::success();
    };
    const auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(entry.bytes.data()), entry.bytes.size());
    if (entry.channel == MediaRtpUdpChannel::Rtp) {
        auto packet = MediaRtpPacketParser::parse(bytes);
        if (!packet) return Result::failure(packet.error());
        // Contract violations belong to the existing protocol discontinuity
        // path, before any successor ownership or cutoff decision.
        if (packet.value().payloadType != m_config.payloadType) return Result::success(IngressDisposition::Process);
        if ((m_decoderFrameTicks && packet.value().ssrc == m_retiredSsrc) ||
            m_protocol->discardRetiredDuplicate(packet.value()))
            return Result::success(IngressDisposition::Consumed);
        if (packet.value().ssrc != member.ssrc && successor != packet.value().ssrc) {
            bool select = true;
            if (m_decoderDrain) {
                auto pair = m_preparedReceiver->observeCandidateSequence(retentionKey,
                    packet.value().ssrc, packet.value().sequenceNumber, entry.observedAtNanoseconds,
                    replay ? &replay->storage : nullptr);
                if (!pair) return Result::failure(pair.error());
                select = pair.value().has_value();
            }
            if (select) {
                auto selected = selectSender(packet.value().ssrc);
                if (!selected) return Result::failure(selected.error());
            }
        }
        retain = retain || packet.value().ssrc != member.ssrc;
    } else if (entry.channel == MediaRtpUdpChannel::Rtcp) {
        if (!retain) {
            auto observation = m_protocol->prepareRtcp(bytes, entry.observedAtNanoseconds,
                member.evaluationTime(mediaSteadyClockNowNs()), MediaRtpByeHandling::PreserveMemberForDrain);
            if (!observation) return Result::failure(observation.error());
            if (observation.value().tracker.rejection || observation.value().tracker.invalidated || observation.value().retireAssembly)
                return Result::success(IngressDisposition::Process); // The original path owns rejection and strong transitions.
        }
        const auto& config = m_protocol->clockConfig();
        auto compound = MediaRtcpCompoundParser::parse(bytes, {config.compositionMode, config.tracker.requireCname});
        if (!compound) return Result::failure(compound.error());
        // RFC 3550 6.2.1: delayed reports from a departed sender cannot
        // establish membership again. Classify each member of a compound.
        const auto retired = [&](std::uint32_t ssrc) {
            return m_decoderFrameTicks && (ssrc == m_retiredSsrc || (!m_decoderDrain && ssrc == m_retiredBeforeDrain));
        };
        const auto memberId = [&](std::uint32_t ssrc) {
            if (retired(ssrc)) return;
            if (ssrc == member.ssrc && entry.observedAtNanoseconds < member.captureCutoffNs) processCurrent = true;
            else retain = true;
        };
        for (const auto packet : compound.value()) {
            if (packet.senderReport && !retired(packet.senderReport->ssrc)) {
                // Decoder handover requires RTP probation even if an SR
                // precedes the first valid sequence. Keep the compound for replay.
                if (!m_decoderFrameTicks) {
                    if (auto selected = selectSender(packet.senderReport->ssrc); !selected)
                        return Result::failure(selected.error());
                }
                memberId(packet.senderReport->ssrc);
            }
            if (packet.receiverReportSsrc) memberId(*packet.receiverReportSsrc);
            for (const auto chunk : packet.sdesChunks) memberId(chunk.ssrc);
            for (const auto source : packet.byeSources) memberId(source.ssrc);
        }
    }
    if (!retain) return Result::success(IngressDisposition::Process);
    auto retained = m_preparedReceiver->retainSuccessorDatagram(retentionKey, entry, replay);
    if (!retained) return Result::failure(retained.error());
    m_closingSuccessorSsrc = successor;
    // A compound containing both members is retained whole and still processed
    // by the original selected-member tracker, including its BYE semantics.
    return Result::success(processCurrent ? IngressDisposition::Process : IngressDisposition::Consumed);
}

std::optional<MediaRtpClosedClockMember> RawRtpInputNode::closedClockMember() const
{
    if (m_decoderDrain) {
        const auto& member = m_decoderDrain->member;
        return MediaRtpClosedClockMember{member.ingressGeneration, member.ssrc, member.closeDeadlineNs};
    }
    if (!sharedRtpDrainEnabled()) return std::nullopt;
    const auto drain = m_syncGroup->sourceDrainSnapshot();
    if (!drain) return std::nullopt;
    const auto& member = m_config.streamKind == MediaStreamKind::Video
        ? drain->request.video : *drain->request.audio;
    if (m_protocol->generation() != member.ingressGeneration) return std::nullopt;
    return MediaRtpClosedClockMember{member.ingressGeneration, member.ssrc, member.closeDeadlineNs};
}

::media::Status RawRtpInputNode::advanceRtpTimers(MediaGraphExecutionContext& context,
    std::int64_t throughNs, std::optional<MediaRtpUdpChannel> observedChannel)
{
    const auto now = std::chrono::steady_clock::time_point(std::chrono::nanoseconds(throughNs));
    if (!orderedRtpDrainEnabled()) {
        auto status = queueClockTransition(context, throughNs);
        if (!status || !m_events.empty()) return status;
        return m_protocol->expire(now);
    }

    // Idle expiry must not overtake observations still in replay, staging or
    // a lease. On delivery the entry itself is the next channel observation.
    // Clock evidence is valid at equality, a reorder gap expires at equality.
    if (!observedChannel || *observedChannel == MediaRtpUdpChannel::Rtcp) {
        const auto deadline = m_protocol->nextClockDeadlineNs();
        if (deadline && throughNs > *deadline) {
            auto evaluationNs = throughNs;
            if (!observedChannel) {
                auto boundary = m_preparedReceiver->captureExclusiveBeforeNs(MediaRtpUdpChannel::Rtcp);
                if (!boundary) return ::media::Status::failure(boundary.error());
                if (!boundary.value()) return ::media::Status::failure(::media::ErrorInfo::internalError(
                    "RTCP capture boundary is missing"));
                evaluationNs = (std::min)(evaluationNs, *boundary.value());
            }
            if (evaluationNs > *deadline) {
                auto status = queueClockTransition(context, evaluationNs);
                if (!status || !m_events.empty()) return status;
            }
        }
    }
    if (observedChannel && *observedChannel != MediaRtpUdpChannel::Rtp)
        return ::media::Status::success();
    auto deadline = m_protocol->nextReorderDeadlineNs();
    if (!deadline || throughNs < *deadline) return ::media::Status::success();
    if (!observedChannel) {
        // A successor cannot fill a gap in the closing member. Its time
        // must not hold the prior member's reorder clock at the cutoff.
        const auto closed = closedClockMember();
        if (closed) *deadline = (std::min)(*deadline, closed->captureCutoffNs);
        // Until BYE is processed either socket can change how a gap expires.
        // An unread replay prefix also prevents proof of idle time.
        auto boundary = m_preparedReceiver->captureExclusiveBeforeNs(
            closed ? std::optional{MediaRtpUdpChannel::Rtp} : std::nullopt);
        if (!boundary) return ::media::Status::failure(boundary.error());
        if (!boundary.value() || *boundary.value() < *deadline) return ::media::Status::success();
    }
    return m_protocol->expire(now);
}

::media::Result<std::optional<std::int64_t>> RawRtpInputNode::sealingWatermark(
    const MediaAvSourceDrainMember& member)
{
    using Result = ::media::Result<std::optional<std::int64_t>>;
    if (!m_preparedReceiver) return Result::failure(::media::ErrorInfo::notInitialized(
        "RTP drain requires its bounded capture receiver"));
    if (m_runtimeIngressBatch || m_pendingReplay) return Result::success(std::nullopt);
    auto watermark = m_preparedReceiver->captureExclusiveBeforeNs(std::nullopt);
    if (!watermark) return Result::failure(watermark.error());
    if (!watermark.value() || *watermark.value() < member.closeDeadlineNs)
        return Result::success(std::nullopt);
    const auto tail = m_protocol->drainSnapshot();
    if (tail.reorderedPackets || tail.pendingItems || !m_packets.empty() || !m_events.empty())
        return Result::success(std::nullopt);
    if (tail.assembly == MediaRtpAssemblyState::Incomplete) discardUnassembledPackets();
    return watermark;
}

::media::Result<bool> RawRtpInputNode::sealDecoderInput(MediaGraphExecutionContext& context)
{
    using Result = ::media::Result<bool>;
    const auto& member = m_decoderDrain->member;
    auto watermark = sealingWatermark(member);
    if (!watermark) return Result::failure(watermark.error());
    if (!watermark.value()) return Result::success(false);

    auto marker = makeMediaBufferRef<MediaControlBuffer>(MediaControlBufferKind::DrainDecoder,
        member.ingressGeneration);
    if (auto status = retireMember(context, member); !status) return Result::failure(status.error());
    m_videoTimeline->startSegment(m_protocol->generation(), *m_decoderFrameTicks);
    if (auto status = releaseSuccessor(m_decoderDrain->retentionKey); !status)
        return Result::failure(status.error());
    if (mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State))
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
            "rtp_source_drain stage=decoder_boundary ingress_generation=" + std::to_string(member.ingressGeneration) +
            " ssrc=" + std::to_string(member.ssrc) +
            " reorder_ns=" + std::to_string(member.closeDeadlineNs - member.observedAtNs) +
            " watermark_after_cutoff_ns=" + std::to_string(*watermark.value() - member.closeDeadlineNs) +
            " accepted_frontier=" + std::to_string(m_nextIngressSequence - 1));
    // A deferred transfer is retried by FFmpegNodeRuntime before this node
    // can read any successor. Do not broadcast a graph-wide flush or EOF.
    m_decoderDrain.reset();
    if (auto status = emitOutput(context, "packet", marker); !status) return Result::failure(status.error());
    return Result::success(true);
}

::media::Result<bool> RawRtpInputNode::sealSharedRtpInput(MediaGraphExecutionContext& context)
{
    using Result = ::media::Result<bool>;
    if (m_generationEnded) return Result::success(true);
    if (!sharedRtpDrainEnabled()) return Result::success(false);
    const auto originalDrain = m_syncGroup->sourceDrainSnapshot();
    if (!originalDrain) return Result::success(false);
    const auto& originalMember = m_config.streamKind == MediaStreamKind::Video
        ? originalDrain->request.video : *originalDrain->request.audio;
    auto watermark = sealingWatermark(originalMember);
    if (!watermark) return Result::failure(watermark.error());
    if (!watermark.value()) return Result::success(false);
    MediaBufferRef marker;
    {
    auto authority = m_syncGroup->reserveGenerationArbitration();
    if (!authority) return Result::failure(authority.error());
    auto disposition = classifyMediaAvGenerationEvidence(authority.value().reacquisition(),
        authority.value().epoch(), originalDrain->request.playbackGeneration);
    if (!disposition) return Result::failure(disposition.error());
    if (disposition.value() == MediaAvGenerationEvidenceDisposition::Retired) return Result::success(true);
    const auto drain = m_syncGroup->sourceDrainSnapshot();
    if (!drain || drain->request.playbackGeneration != originalDrain->request.playbackGeneration)
        return Result::failure(::media::ErrorInfo::invalidArgument("Shared RTP drain changed before seal"));
    const auto& member = m_config.streamKind == MediaStreamKind::Video ? drain->request.video : *drain->request.audio;
    if (!authority.value().epoch().outputPermitted || member.ingressGeneration != originalMember.ingressGeneration ||
        member.ssrc != originalMember.ssrc || member.closeDeadlineNs != originalMember.closeDeadlineNs)
        return Result::failure(::media::ErrorInfo::invalidArgument("Shared RTP seal changed closing member"));
    marker = makeMediaBufferRef<MediaControlBuffer>(MediaControlBufferKind::EndGeneration,
        drain->request.playbackGeneration);
    auto sealed = m_syncGroup->sealSourceDrainInput(drain->request.playbackGeneration,
        m_config.streamKind, originalMember.ingressGeneration, m_nextIngressSequence - 1);
    if (!sealed) return Result::failure(sealed.error());
    m_sealedSharedMember = member;
    m_generationEnded = true;
    }
    if (mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) {
        const auto sealedAtNs = mediaSteadyClockNowNs();
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
            MediaGraphDiagnosticPhase::RuntimeNode,
            "rtp_source_drain stage=input_sealed generation=" +
            std::to_string(originalDrain->request.playbackGeneration) +
            " stream=" + mediaGraphDiagnosticStreamKindName(m_config.streamKind) +
            " read_timeout_ms=" + std::to_string(m_cancellableReadTimeoutMs) +
            " reorder_ns=" + std::to_string(originalMember.closeDeadlineNs - originalMember.observedAtNs) +
            " watermark_after_cutoff_ns=" + std::to_string(*watermark.value() - originalMember.closeDeadlineNs) +
            " sealed_after_cutoff_ns=" + std::to_string(sealedAtNs - originalMember.closeDeadlineNs) +
            " accepted_frontier=" + std::to_string(m_nextIngressSequence - 1));
    }
    auto emitted = emitOutput(context, "packet", marker);
    if (!emitted) return Result::failure(emitted.error());
    return Result::success(true);
}
} // namespace media::ffmpeg::graph
