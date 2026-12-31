#include "internal/graph/utils/MediaCleanupError.h"
#include "internal/graph/nodes/output/MediaScheduledDatagramSenderNode.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/runtime/buffer/MediaDatagramTransportPlanBuffer.h"
#include "internal/graph/runtime/buffer/MediaWireDatagramBatchBuffer.h"
#include "internal/graph/runtime/context/MediaGraphExecutionContext.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <iterator>
#include <limits>
#include <new>
#include <sstream>
#include <string_view>
#include <utility>
#include <vector>

namespace media::ffmpeg::graph {

MediaScheduledDatagramSenderNode::MediaScheduledDatagramSenderNode(
    MediaNodeId nodeId,
    MediaProtocolOutputSessionKey plannedSession,
    MediaTranscodeStreamSet streamSet,
    MediaScheduledDatagramSenderNodeDependencies dependencies) noexcept
    : FFmpegNodeRuntime(nodeId, staticKind(), "MediaScheduledDatagramSenderNode"),
      m_plannedSession(std::move(plannedSession)),
      m_streamSet(streamSet),
      m_clock(std::move(dependencies.clock)),
      m_portFactory(std::move(dependencies.portFactory))
{
}

MediaScheduledDatagramSenderNode::~MediaScheduledDatagramSenderNode() = default;

::media::Result<std::unique_ptr<MediaScheduledDatagramSenderNode>>
MediaScheduledDatagramSenderNode::create(
    MediaNodeId nodeId,
    MediaProtocolOutputSessionKey plannedSession,
    MediaTranscodeStreamSet streamSet,
    MediaScheduledDatagramSenderNodeDependencies dependencies)
{
    using Result = ::media::Result<std::unique_ptr<MediaScheduledDatagramSenderNode>>;
    if (!nodeId.isValid() || !plannedSession.valid() || !dependencies.clock ||
        !dependencies.portFactory ||
        dependencies.clock->sessionKey() != plannedSession ||
        dependencies.clock->streamSet() != streamSet) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "scheduled datagram sender requires exact clock and transport dependencies"));
    }
    auto node = std::unique_ptr<MediaScheduledDatagramSenderNode>(
        new (std::nothrow) MediaScheduledDatagramSenderNode(
            nodeId, std::move(plannedSession), streamSet,
            std::move(dependencies)));
    if (!node) {
        return Result::failure(::media::ErrorInfo::allocationFailed(
            "MediaScheduledDatagramSenderNode"));
    }
    try {
        node->m_generationPurge = std::make_shared<MediaOwnerThreadGenerationPurge>();
    } catch (const std::bad_alloc&) {
        return Result::failure(::media::ErrorInfo::allocationFailed("sender generation purge mailbox"));
    }
    return Result::success(std::move(node));
}

MediaNodeKind MediaScheduledDatagramSenderNode::staticKind() noexcept
{
    return MediaNodeKind::ScheduledDatagramSender;
}

::media::Status MediaScheduledDatagramSenderNode::validatePorts(
    MediaGraphExecutionContext& context) const
{
    const auto* plan = context.findInputChannel(nodeId(), "plan");
    const auto* batch = context.findInputChannel(nodeId(), "batch");
    const auto* graph = context.graph();
    const auto* planPort = graph ? graph->findInputPort(nodeId(), "plan") : nullptr;
    const auto* batchPort = graph ? graph->findInputPort(nodeId(), "batch") : nullptr;
    std::size_t planChannels = 0;
    std::size_t batchChannels = 0;
    bool channelTypesValid = true;
    for (const auto* channel : context.inputChannels(nodeId())) {
        if (!channel) {
            channelTypesValid = false;
            continue;
        }
        if (planPort && channel->binding().to.portId == planPort->id) {
            ++planChannels;
            channelTypesValid = channelTypesValid &&
                channel->binding().streamKind == MediaStreamKind::Metadata &&
                channel->binding().payloadKind ==
                    MediaPayloadKind::DatagramTransportPlan;
        } else if (batchPort &&
                   channel->binding().to.portId == batchPort->id) {
            ++batchChannels;
            channelTypesValid = channelTypesValid &&
                channel->binding().streamKind == MediaStreamKind::Metadata &&
                channel->binding().payloadKind ==
                    MediaPayloadKind::WireDatagramBatch;
        } else {
            channelTypesValid = false;
        }
    }
    if (!context.outputChannels(nodeId()).empty() || !plan || !batch ||
        !planPort || !batchPort || planChannels != 1 || batchChannels == 0 ||
        !channelTypesValid ||
        plan->binding().streamKind != MediaStreamKind::Metadata ||
        plan->binding().payloadKind != MediaPayloadKind::DatagramTransportPlan ||
        batch->binding().streamKind != MediaStreamKind::Metadata ||
        batch->binding().payloadKind != MediaPayloadKind::WireDatagramBatch) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "scheduled datagram sender requires exact transport plan and scheduled wire inputs"));
    }
    return ::media::Status::success();
}

::media::Status MediaScheduledDatagramSenderNode::bindVideoRecovery(
    std::shared_ptr<std::atomic_bool> request)
{
    if (!request || m_videoRecovery || m_scopeWakeup)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "sender requires one prestart encoding group recovery signal"));
    m_videoRecovery = std::move(request);
    return ::media::Status::success();
}

::media::Status MediaScheduledDatagramSenderNode::bindServiceScopeArbiter(
    std::shared_ptr<MediaDatagramServiceScopeArbiter> arbiter)
{
    if (!arbiter || m_scopeArbiter || m_scopeWakeup)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "sender requires exactly one prestart planned service scope"));
    m_scopeArbiter = std::move(arbiter);
    return ::media::Status::success();
}

::media::Status MediaScheduledDatagramSenderNode::start(
    MediaGraphExecutionContext& context)
{
    if (!m_scopeArbiter) return ::media::Status::failure(::media::ErrorInfo::notInitialized(
        "sender requires its planned shared service scope before start"));
    m_scopeWakeup = context.sharedNodeWakeup(nodeId());
    auto purgeStarted = m_generationPurge->start(m_scopeWakeup);
    if (!purgeStarted) return purgeStarted;
    m_completedPurge.reset();
    m_scopeMember.reset();
    m_session.reset();
    m_pacingController.reset();
    m_serviceLedger.reset();
    m_pendingBatch.reset();
    m_reservationObservation = {};
    m_batchObservation = {};
    m_completedBatchObservation = {};
    m_worstSuccessfulSubmit.reset();
    {
        std::lock_guard lock(m_videoReadyMutex);
        m_videoReadyEvidence.reset();
    }
    m_generation.reset();
    m_serviceScopeId.clear();
    m_executionMode = MediaDatagramTransmitExecutionMode::UserspaceNonblocking;
    m_wireOverheadBytes.clear();
    m_endpointDatagrams.clear();
    m_endpointBytes.clear();
    m_endpointIds.clear();
    m_submitEntry = {};
    m_queuedWireBatches.clear();
    m_burstWireBytes = 0;
    m_maximumBatchDatagrams = 0;
    m_maximumBatchBytes = 0;
    m_maximumBacklogDatagrams = 0;
    m_maximumBacklogBytes = 0;
    m_queuedWireDatagrams = 0;
    m_queuedWireBytes = 0;
    m_nextScheduledSequence.reset();
    m_state = SubmitState::WaitReservation;
    m_nextDatagram = 0;
    m_groupBegin = 0;
    m_groupPacingReservation.reset();
    m_groupEndpointId = 0;
    m_groupNotBefore = MediaRunningTime::fromNanoseconds(0);
    m_groupDeadline = MediaRunningTime::fromNanoseconds(0);
    m_groupDeadlineSubmitAttempted = false;
    m_terminalFailure.reset();
    m_wakeup.reset();
    m_batches = 0;
    m_datagrams = 0;
    m_bytes = 0;
    m_wouldBlockEvents = 0;
    m_writableWaits = 0;
    m_videoRecoveryRequests = 0;
    m_randomAccessPrefixSubmitted = false;
    m_lateSubmittedDatagrams = 0;
    m_expiryDecisions = {};
    m_deadlineMisses = 0;
    m_pressureFailures = 0;
    m_partialSubmittedFailures = 0;
    m_ambiguousSubmittedFailures = 0;
    m_diagnosticsEmitted = false;
    auto valid = validatePorts(context);
    return valid ? FFmpegNodeRuntime::start(context) : valid;
}

::media::Status MediaScheduledDatagramSenderNode::bindPlan(
    const MediaDatagramTransportPlanBuffer& planBuffer)
{
    const auto& plan = planBuffer.plan();
    auto activation = m_clock->currentActivation();
    if (!activation || !planBuffer.globalSequence() ||
        plan.shaping.sessionKey() != m_plannedSession.value() ||
        activation.value().generation != plan.shaping.generation() ||
        (m_generation && plan.shaping.generation() <= *m_generation) ||
        ((m_generation || m_completedPurge) && (!m_completedPurge ||
            plan.shaping.generation() != m_completedPurge->nextGeneration ||
            activation.value().completedTransitionSequence != m_completedPurge->transitionSequence)) ||
        plan.shaping.serviceScope().scopeId.empty() ||
        plan.localEndpoints.size() != plan.shaping.endpoints().size()) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "scheduled datagram sender plan differs from active session or generation"));
    }

    std::vector<MediaDatagramTransmitEndpointBinding> bindings;
    bindings.reserve(plan.localEndpoints.size());
    for (const auto& local : plan.localEndpoints) {
        if (!plan.shaping.endpoint(local.endpointId)) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "scheduled datagram sender local endpoint is outside service scope"));
        }
        auto endpoint = MediaUdpDatagramEndpoint::create(
            local.addressFamily, local.numericAddress, local.port);
        if (!endpoint) return ::media::Status::failure(endpoint.error());
        bindings.push_back(MediaDatagramTransmitEndpointBinding{
            local.endpointId, std::move(endpoint).value()});
    }

    MediaDatagramTransmitExecutionPlan execution{
        MediaDatagramTransmitExecutionMode::UserspaceNonblocking,
        "common userspace nonblocking Datagram pacing baseline",
        std::nullopt};
    if (!m_queuedWireBatches.empty() || m_pendingBatch) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "scheduled datagram sender cannot rebind with queued wire work"));
    }
    const auto& scope = m_scopeArbiter->contract();
    const auto& plannedScope = plan.shaping.serviceScope();
    if (scope.kind != plannedScope.kind || scope.scopeId != plannedScope.scopeId ||
        scope.coverageAuthority != plannedScope.coverageAuthority ||
        scope.capacityWireBytesPerSecond != plan.shaping.serviceCurve().maximumWireBytesPerSecond)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "sender transport plan differs from shared physical service scope"));
    if (!m_scopeMember) {
        auto joined = m_scopeArbiter->join(m_scopeWakeup, m_clock->clockDomainIdentity());
        if (!joined) return ::media::Status::failure(joined.error());
        m_scopeMember = std::move(joined).value();
    }
    if (m_session) {
        if (auto resumed = m_session->resume(plan.shaping, bindings, execution); !resumed) return resumed;
    } else {
        if (auto valid = MediaDatagramTransmitSession::validateActivation(
                plan.shaping, bindings, execution); !valid) return valid;
        auto session = MediaDatagramTransmitSession::create(
            plan.shaping, std::move(bindings), std::move(execution), *m_portFactory);
        if (!session) return ::media::Status::failure(session.error());
        m_session = std::move(session).value();
    }
    m_diagnosticsEmitted = false;
    MediaDatagramPacingContract pacingContract{
        plan.shaping.sessionKey(), plan.shaping.serviceScope().scopeId,
        plan.shaping.generation(),
        plan.shaping.serviceCurve().pacingWireBytesPerSecond,
        plan.shaping.serviceCurve().maximumWireBytesPerSecond,
        plan.shaping.backlog().targetResidence};
    if (m_pacingController) {
        auto rebound = m_pacingController->rebind(std::move(pacingContract));
        if (!rebound) return rebound;
    } else {
        auto pacing = MediaDatagramPacingController::create(
            std::move(pacingContract));
        if (!pacing) return ::media::Status::failure(pacing.error());
        m_pacingController = std::move(pacing).value();
    }
    m_serviceLedger = planBuffer.globalSequence();
    m_generation = plan.shaping.generation();
    m_recoveryState = RecoveryState::Healthy;
    m_randomAccessPrefixSubmitted = false;
    m_serviceScopeId = plan.shaping.serviceScope().scopeId;
    m_executionMode = MediaDatagramTransmitExecutionMode::UserspaceNonblocking;
    m_wireOverheadBytes.clear();
    m_endpointIds.clear();
    m_endpointDatagrams.clear();
    m_endpointBytes.clear();
    for (const auto& endpoint : plan.shaping.endpoints()) {
        m_endpointIds.push_back(endpoint.endpointId);
        m_endpointDatagrams.emplace(endpoint.endpointId, 0);
        m_endpointBytes.emplace(endpoint.endpointId, 0);
        m_wireOverheadBytes.emplace(
            endpoint.endpointId,
            endpoint.mtuEvidence.ipHeaderBytes +
                endpoint.mtuEvidence.transportHeaderBytes);
    }
    m_burstWireBytes = plan.shaping.serviceCurve().burstWireBytes;
    m_maximumBatchDatagrams = plan.shaping.batch().maximumDatagrams;
    m_maximumBatchBytes = plan.shaping.batch().maximumBytes;
    m_maximumBacklogDatagrams = plan.shaping.backlog().maximumDatagrams;
    m_maximumBacklogBytes = plan.shaping.backlog().maximumBytes;
    const auto snapshot = m_serviceLedger->snapshot();
    m_nextScheduledSequence = snapshot.nextGlobalSequence;
    if (m_maximumBacklogDatagrams > m_queuedWireBatches.max_size()) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "scheduled datagram sender batch capacity is not representable"));
    }
    try {
        m_queuedWireBatches.reserve(
            static_cast<std::size_t>(m_maximumBacklogDatagrams));
    } catch (const std::bad_alloc&) {
        return ::media::Status::failure(::media::ErrorInfo::allocationFailed(
            "scheduled datagram sender submit storage"));
    }
    return ::media::Status::success();
}

::media::Result<bool> MediaScheduledDatagramSenderNode::waitUntil(
    MediaRunningTime deadline, MediaDatagramTimerPhase phase)
{
    const bool scope = phase == MediaDatagramTimerPhase::SharedScope;
    auto& started = scope ? m_reservationObservation.scopeWaitStartedAt : m_reservationObservation.waitStartedAt;
    auto& completed = scope ? m_reservationObservation.scopeWaitCompletedAt : m_reservationObservation.waitCompletedAt;
    const auto token = m_generationPurge->waitStopToken();
    std::stop_callback wakeOnPurge(token, [this] { m_wakeup.notify(); });
    const bool observe = mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State);
    struct Capture final {
        std::optional<MediaDatagramWaitAttempt> pending;
        MediaDatagramWaitObservation& reservation;
        MediaDatagramWaitObservation& batch;
        void complete(std::optional<std::int64_t> master, std::optional<std::int64_t> steady) noexcept
        {
            if (!pending) return;
            pending->nextMasterNs = master;
            pending->nextSteadyNs = steady;
            reservation.observe(*pending);
            batch.observe(*pending);
            pending.reset();
        }
        ~Capture() { complete(std::nullopt, std::nullopt); }
    } capture{{}, scope ? m_reservationObservation.scopeWaits : m_reservationObservation.waits,
        scope ? m_batchObservation.scopeWaits : m_batchObservation.waits};
    while (true) {
        const auto sequence = m_wakeup.sequence();
        if (token.stop_requested()) return ::media::Result<bool>::success(false);
        auto now = m_clock->now();
        const auto sampledSteady = observe ? std::optional<std::int64_t>(mediaSteadyClockNowNs()) : std::nullopt;
        capture.complete(now ? std::optional<std::int64_t>(now.value().nanoseconds()) : std::nullopt,
            sampledSteady);
        if (!now) return ::media::Result<bool>::failure(now.error());
        if (!started) started = now.value();
        if (now.value() >= deadline) {
            completed = now.value();
            return ::media::Result<bool>::success(true);
        }
        const auto remaining = deadline.nanoseconds() - now.value().nanoseconds();
        if (observe) {
            capture.pending.emplace(MediaDatagramWaitAttempt{
                m_pendingBatch->m_datagrams[m_groupBegin].globalSequence(),
                deadline.nanoseconds(), now.value().nanoseconds(), *sampledSteady,
                remaining, {}, std::nullopt, std::nullopt, std::nullopt});
        }
        auto waited = m_wakeup.wait(
            sequence, MediaNodeDeadlineWakePolicy::InputOrDeadline,
            std::chrono::nanoseconds(remaining), capture.pending ? &capture.pending->wait : nullptr);
        if (capture.pending && waited) capture.pending->outcome = waited.value();
        if (!waited) return ::media::Result<bool>::failure(waited.error());
        if (waited.value() == MediaNodeWakeup::WaitOutcome::Interrupted) {
            if (token.stop_requested()) return ::media::Result<bool>::success(false);
            return ::media::Result<bool>::failure(::media::ErrorInfo::cancelled(
                "scheduled datagram sender reservation wait was interrupted"));
        }
    }
}

::media::Result<bool> MediaScheduledDatagramSenderNode::beginSubmitGroup()
{
    if (!m_pendingBatch || !m_generation || !m_session ||
        !m_pacingController ||
        m_nextDatagram >= m_pendingBatch->m_datagrams.size()) {
        return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
            "scheduled datagram sender has no reservable wire job"));
    }
    auto& first = m_pendingBatch->m_datagrams[m_nextDatagram];
    if (first.generation() != *m_generation ||
        !m_pendingBatch->m_commitSlice || !m_pendingBatch->m_commitSlice->valid()) {
        return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
            "scheduled wire job violates generation or commit ownership"));
    }
    m_groupBegin = m_nextDatagram;
    const auto overhead = m_wireOverheadBytes.find(first.endpointId());
    if (overhead == m_wireOverheadBytes.end() ||
        first.bytes().size() > m_maximumBatchBytes ||
        first.bytes().size() + overhead->second > m_burstWireBytes) {
        ++m_pressureFailures;
        return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
            "scheduled wire job exceeds the activated batch or burst envelope"));
    }
    m_groupEndpointId = first.endpointId();
    m_reservationObservation.snapshotStartedAt = mediaDiagnosticMasterClockNow(*m_clock);
    auto queue = m_serviceLedger->pacingQueueSnapshot(*m_clock);
    m_reservationObservation.snapshotCompletedAt = mediaDiagnosticMasterClockNow(*m_clock);
    if (!queue) return ::media::Result<bool>::failure(queue.error());
    m_reservationObservation.snapshotSampledAt = queue.value().sampledAt;
    auto pacing = m_pacingController->reserve(
        MediaDatagramPacingJob{
            first.generation(), first.endpointId(), first.globalSequence(),
            static_cast<std::uint64_t>(first.bytes().size()) + overhead->second,
            first.canonicalRelease(), first.canonicalDeadline(),
            MediaDatagramPacingQueueState{
                queue.value().wireBytes,
                queue.value().averageResidence}, first.m_layout.minimumPacingRate},
        queue.value().sampledAt);
    m_reservationObservation.reservationCompletedAt = mediaDiagnosticMasterClockNow(*m_clock);
    if (!pacing) {
        m_reservationObservation.logFailure("reservation_failed", first.generation(), first.endpointId(),
            first.globalSequence(), first.canonicalRelease(), first.canonicalDeadline(),
            first.protocolDeadlineObservation(), pacing.error());
        return ::media::Result<bool>::failure(pacing.error());
    }
    if (auto expiry = std::get_if<MediaRunningTime>(&pacing.value())) {
        const auto activatedAt = m_reservationObservation.activationStartedAt;
        if (first.canonicalRelease() > *expiry)
            ++m_expiryDecisions.reservationAlreadyInfeasibleAtRelease;
        else if (!activatedAt)
            ++m_expiryDecisions.reservationActivationTimeUnavailable;
        else {
            auto& category = *activatedAt > *expiry
                ? m_expiryDecisions.reservationExpiredBeforeBatchActivation
                : (m_batchObservedWouldBlock ? m_expiryDecisions.reservationExpiredAfterBatchWouldBlock
                                             : m_expiryDecisions.reservationExpiredAfterBatchActivation);
            ++category.count;
            if (!category.first && mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) {
                category.first.emplace(MediaDatagramExpiryObservation{
                    first.generation(), first.endpointId(), first.globalSequence(),
                    first.canonicalRelease(), first.canonicalDeadline(), *expiry,
                    first.protocolDeadlineObservation(), m_nextDatagram,
                    m_pendingBatch->m_datagrams.size(), m_batchObservedWouldBlock,
                    m_reservationObservation, m_completedBatchObservation, m_batchObservation});
            }
        }
        m_groupDeadline = *expiry;
        return ::media::Result<bool>::success(false);
    }
    m_groupReservedAt = queue.value().sampledAt;
    m_groupPacingReservation = std::get<MediaDatagramPacingReservation>(pacing.value());
    m_groupNotBefore = m_groupPacingReservation->notBefore;
    m_groupDeadline = m_groupPacingReservation->notAfter;
    if (m_groupNotBefore > m_groupDeadline) {
        return ::media::Result<bool>::failure(::media::ErrorInfo::ioFailure(
            "scheduled wire job cannot satisfy its GBRA completion deadline"));
    }
    m_submitEntry = {first.bytes(), first.globalSequence(), m_groupDeadline, std::nullopt};
    m_groupDeadlineSubmitAttempted = false;
    auto prepared = m_pendingBatch->prepareNextSubmit(m_nextDatagram);
    if (!prepared) return ::media::Result<bool>::failure(prepared.error());
    return ::media::Result<bool>::success(true);
}

::media::Status MediaScheduledDatagramSenderNode::preflightBatchTelemetry(
    const MediaWireDatagramBatchBuffer& batch) const
{
    if (batch.m_datagrams.empty() ||
        batch.m_datagrams.size() > m_maximumBatchDatagrams ||
        m_batches == (std::numeric_limits<std::uint64_t>::max)() ||
        batch.m_datagrams.size() >
            (std::numeric_limits<std::uint64_t>::max)() - m_datagrams) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "scheduled datagram sender batch telemetry overflowed"));
    }
    std::uint64_t batchBytes = 0;
    for (const auto& datagram : batch.m_datagrams) {
        if (m_endpointDatagrams.find(datagram.endpointId()) ==
                m_endpointDatagrams.end() ||
            m_endpointBytes.find(datagram.endpointId()) ==
                m_endpointBytes.end() ||
            datagram.bytes().size() >
                (std::numeric_limits<std::uint64_t>::max)() - batchBytes) {
            return ::media::Status::failure(::media::ErrorInfo::internalError(
                "scheduled datagram sender batch endpoint or byte telemetry is invalid"));
        }
        batchBytes += static_cast<std::uint64_t>(datagram.bytes().size());
    }
    if (batchBytes > (std::numeric_limits<std::uint64_t>::max)() - m_bytes) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "scheduled datagram sender batch byte telemetry overflowed"));
    }
    for (const auto endpointId : m_endpointIds) {
        std::uint64_t endpointDatagramCount = 0;
        std::uint64_t endpointByteCount = 0;
        for (const auto& datagram : batch.m_datagrams) {
            if (datagram.endpointId() != endpointId) continue;
            if (endpointDatagramCount ==
                    (std::numeric_limits<std::uint64_t>::max)() ||
                datagram.bytes().size() >
                    (std::numeric_limits<std::uint64_t>::max)() -
                        endpointByteCount) {
                return ::media::Status::failure(::media::ErrorInfo::internalError(
                    "scheduled datagram sender endpoint batch telemetry overflowed"));
            }
            ++endpointDatagramCount;
            endpointByteCount +=
                static_cast<std::uint64_t>(datagram.bytes().size());
        }
        const auto datagrams = m_endpointDatagrams.find(endpointId);
        const auto bytes = m_endpointBytes.find(endpointId);
        if (datagrams == m_endpointDatagrams.end() ||
            bytes == m_endpointBytes.end() ||
            endpointDatagramCount >
                (std::numeric_limits<std::uint64_t>::max)() - datagrams->second ||
            endpointByteCount >
                (std::numeric_limits<std::uint64_t>::max)() - bytes->second) {
            return ::media::Status::failure(::media::ErrorInfo::internalError(
                "scheduled datagram sender endpoint cumulative telemetry overflowed"));
        }
    }
    return ::media::Status::success();
}

::media::Status MediaScheduledDatagramSenderNode::enqueueWireBatch(
    std::shared_ptr<MediaWireDatagramBatchBuffer> batch)
{
    if (!batch || batch->m_datagrams.empty() || !m_nextScheduledSequence ||
        batch->m_datagrams.size() > m_maximumBacklogDatagrams) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "common pacing sender requires one ordered bounded wire batch"));
    }
    const auto first = batch->m_datagrams.front().globalSequence();
    const auto last = batch->m_datagrams.back().globalSequence();
    if (first < *m_nextScheduledSequence || last < first) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "common pacing sender rejects stale or wrapped wire sequence"));
    }

    std::uint64_t wireBytes = 0;
    for (const auto& datagram : batch->m_datagrams) {
        const auto overhead = m_wireOverheadBytes.find(datagram.endpointId());
        const auto payloadBytes =
            static_cast<std::uint64_t>(datagram.bytes().size());
        if (overhead == m_wireOverheadBytes.end() ||
            payloadBytes > (std::numeric_limits<std::uint64_t>::max)() -
                               overhead->second ||
            payloadBytes + overhead->second >
                (std::numeric_limits<std::uint64_t>::max)() - wireBytes) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "common pacing sender wire cost is not representable"));
        }
        wireBytes += payloadBytes + overhead->second;
    }
    const auto datagrams =
        static_cast<std::uint64_t>(batch->m_datagrams.size());
    if (datagrams > m_maximumBacklogDatagrams - m_queuedWireDatagrams ||
        wireBytes > m_maximumBacklogBytes - m_queuedWireBytes) {
        ++m_pressureFailures;
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "common pacing sender ordered queue exceeds planner backlog"));
    }

    auto position = std::lower_bound(
        m_queuedWireBatches.begin(), m_queuedWireBatches.end(), first,
        [](const QueuedWireBatch& queued, std::uint64_t sequence) {
            return queued.firstGlobalSequence < sequence;
        });
    if ((position != m_queuedWireBatches.end() &&
         last >= position->firstGlobalSequence) ||
        (position != m_queuedWireBatches.begin() &&
         std::prev(position)->lastGlobalSequence >= first)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "common pacing sender rejects overlapping wire sequence ranges"));
    }
    try {
        m_queuedWireBatches.insert(
            position, QueuedWireBatch{first, last, wireBytes, std::move(batch)});
    } catch (const std::bad_alloc&) {
        return ::media::Status::failure(::media::ErrorInfo::allocationFailed(
            "common pacing sender ordered wire queue"));
    }
    m_queuedWireDatagrams += datagrams;
    m_queuedWireBytes += wireBytes;
    m_maximumQueuedWireBatches = (std::max)(
        m_maximumQueuedWireBatches,
        static_cast<std::uint64_t>(m_queuedWireBatches.size()));
    m_maximumQueuedWireDatagrams = (std::max)(
        m_maximumQueuedWireDatagrams, m_queuedWireDatagrams);
    m_maximumQueuedWireBytes = (std::max)(
        m_maximumQueuedWireBytes, m_queuedWireBytes);
    return ::media::Status::success();
}

::media::Result<bool>
MediaScheduledDatagramSenderNode::activateNextWireBatch()
{
    using Result = ::media::Result<bool>;
    if (m_pendingBatch || m_queuedWireBatches.empty()) {
        return Result::success(false);
    }
    if (!m_nextScheduledSequence ||
        m_queuedWireBatches.front().firstGlobalSequence !=
            *m_nextScheduledSequence) {
        return Result::success(false);
    }
    auto& queued = m_queuedWireBatches.front();
    const auto activationStartedAt = mediaDiagnosticMasterClockNow(*m_clock);
    if (queued.lastGlobalSequence ==
        (std::numeric_limits<std::uint64_t>::max)()) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "common pacing sender next sequence would overflow"));
    }
    auto publication = m_clock->reserveCommit(*m_generation);
    if (!publication) {
        if (publication.error().code == ::media::ErrorCode::Cancelled ||
            publication.error().code == ::media::ErrorCode::WouldBlock)
            return Result::failure(::media::ErrorInfo::wouldBlock("sender is waiting for generation purge"));
        return Result::failure(publication.error());
    }
    auto scheduledAt = m_clock->now();
    if (!scheduledAt) return Result::failure(scheduledAt.error());
    if (!queued.batch->m_commitSlice) return Result::failure(::media::ErrorInfo::internalError(
        "scheduled batch has no bound commit slice"));
    auto scheduled = queued.batch->m_commitSlice->scheduleAll(
        scheduledAt.value());
    if (!scheduled) return Result::failure(scheduled.error());
    const auto datagrams = static_cast<std::uint64_t>(
        queued.batch->m_datagrams.size());
    if (datagrams > m_queuedWireDatagrams ||
        queued.wireBytes > m_queuedWireBytes) {
        return Result::failure(::media::ErrorInfo::internalError(
            "common pacing sender ordered queue accounting underflowed"));
    }
    m_pendingBatch = std::move(queued.batch);
    m_batchObservedWouldBlock = false;
    m_batchObservation = {};
    m_batchObservation.generation = *m_generation;
    m_batchObservation.firstSequence = queued.firstGlobalSequence;
    m_batchObservation.lastSequence = queued.lastGlobalSequence;
    m_batchObservation.firstRelease = m_pendingBatch->m_datagrams.front().canonicalRelease();
    m_batchObservation.firstDeadline = m_pendingBatch->m_datagrams.front().canonicalDeadline();
    m_batchObservation.lastRelease = m_pendingBatch->m_datagrams.back().canonicalRelease();
    m_batchObservation.lastDeadline = m_pendingBatch->m_datagrams.back().canonicalDeadline();
    *m_nextScheduledSequence = queued.lastGlobalSequence + 1;
    m_queuedWireDatagrams -= datagrams;
    m_queuedWireBytes -= queued.wireBytes;
    m_queuedWireBatches.erase(m_queuedWireBatches.begin());
    m_nextDatagram = 0;
    m_state = SubmitState::WaitReservation;
    m_reservationObservation = {};
    m_reservationObservation.activationStartedAt = activationStartedAt;
    m_reservationObservation.activationCompletedAt = mediaDiagnosticMasterClockNow(*m_clock);
    return Result::success(true);
}

bool MediaScheduledDatagramSenderNode::allBatchInputsDrained(
    MediaGraphExecutionContext& context) const noexcept
{
    const auto* graph = context.graph();
    const auto* batchPort = graph
        ? graph->findInputPort(nodeId(), "batch")
        : nullptr;
    if (!batchPort) return false;
    bool found = false;
    for (const auto* channel : context.inputChannels(nodeId())) {
        if (!channel || channel->binding().to.portId != batchPort->id) {
            continue;
        }
        found = true;
        if (!channel->drained()) return false;
    }
    return found;
}

std::optional<MediaVideoOutputReadyEvidence>
MediaScheduledDatagramSenderNode::videoReadyEvidence() const noexcept
{
    std::lock_guard lock(m_videoReadyMutex);
    return m_videoReadyEvidence;
}

bool MediaScheduledDatagramSenderNode::resolveVideoFragment(
    MediaWireMediaBoundary boundary, bool submitted) noexcept
{
    // Only the sender knows which video fragments actually missed service.
    // Coalesce losses until a complete random access unit reaches the transport.
    if (!submitted && boundary != MediaWireMediaBoundary::None && m_videoRecovery &&
        m_recoveryState == RecoveryState::Healthy)
        m_recoveryState = RecoveryState::AwaitingService;
    bool complete = false;
    switch (boundary) {
    case MediaWireMediaBoundary::VideoMedia:
        if (submitted && m_recoveryState == RecoveryState::AwaitingService) {
            m_recoveryState = RecoveryState::Requested;
            ++m_videoRecoveryRequests;
            m_videoRecovery->store(true, std::memory_order_relaxed);
        }
        break;
    case MediaWireMediaBoundary::VideoRandomAccessUnitComplete:
        m_randomAccessPrefixSubmitted = false;
        complete = submitted;
        break;
    case MediaWireMediaBoundary::VideoRandomAccessUnitBegin:
        m_randomAccessPrefixSubmitted = submitted;
        break;
    case MediaWireMediaBoundary::VideoRandomAccessUnitFragment:
        m_randomAccessPrefixSubmitted = m_randomAccessPrefixSubmitted && submitted;
        break;
    case MediaWireMediaBoundary::VideoRandomAccessUnitEnd:
        complete = std::exchange(m_randomAccessPrefixSubmitted, false) && submitted;
        break;
    case MediaWireMediaBoundary::None:
        break;
    }
    if (complete) m_recoveryState = RecoveryState::Healthy;
    return complete;
}

::media::Status MediaScheduledDatagramSenderNode::recordSubmittedPrefix(
    std::size_t count,
    MediaRunningTime submitCompletedAt,
    std::optional<MediaRunningTime> scopeAvailableAt)
{
    if (!m_pendingBatch || count == 0 ||
        m_nextDatagram > m_pendingBatch->m_datagrams.size() ||
        count > m_pendingBatch->m_datagrams.size() - m_nextDatagram) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "scheduled datagram sender has no valid submitted prefix"));
    }
    if (count != 1 || !m_groupPacingReservation ||
        m_groupPacingReservation->globalSequence !=
            m_pendingBatch->m_datagrams[m_nextDatagram].globalSequence()) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "submitted datagram has no matching pacing service reservation"));
    }
    if (!m_pendingBatch->m_commitSlice) return ::media::Status::failure(::media::ErrorInfo::internalError(
        "submitted batch has no bound commit slice"));
    const auto& protocol = m_pendingBatch->m_datagrams[m_nextDatagram].protocolDeadlineObservation();
    const MediaDatagramSubmittedService service{
            m_pendingBatch->m_datagrams[m_nextDatagram].generation(),
            m_groupPacingReservation->globalSequence, submitCompletedAt,
            m_groupPacingReservation->serviceDuration, scopeAvailableAt,
            m_groupPacingReservation->notBefore,
            protocol && protocol->publication
                ? std::optional(protocol->publication->publicationIdentity) : std::nullopt,
            protocol && protocol->protectsMediaPublication};
    auto committed = m_pendingBatch->m_commitSlice->resolvePrefix(count, submitCompletedAt, &service);
    if (!committed) return committed;

    std::uint64_t submittedBytes = 0;
    for (std::size_t index = m_nextDatagram;
         index < m_nextDatagram + count; ++index) {
        const auto& datagram = m_pendingBatch->m_datagrams[index];
        const auto bytes = static_cast<std::uint64_t>(datagram.bytes().size());
        submittedBytes += bytes;
        auto endpointDatagrams = m_endpointDatagrams.find(datagram.endpointId());
        auto endpointBytes = m_endpointBytes.find(datagram.endpointId());
        ++endpointDatagrams->second;
        endpointBytes->second += bytes;
        if (resolveVideoFragment(datagram.m_layout.mediaBoundary, true)) {
            std::lock_guard lock(m_videoReadyMutex);
            if (!m_videoReadyEvidence) {
                m_videoReadyEvidence = MediaVideoOutputReadyEvidence{
                    datagram.generation(), datagram.globalSequence(), submitCompletedAt.nanoseconds()};
            }
        }
    }
    m_datagrams += static_cast<std::uint64_t>(count);
    m_bytes += submittedBytes;
    m_nextDatagram += count;
    return ::media::Status::success();
}

::media::Result<MediaNodeProcessResult>
MediaScheduledDatagramSenderNode::failSubmit(
    const MediaDatagramTransmitError& error,
    MediaRunningTime submitStartedAt,
    MediaRunningTime submitCompletedAt,
    std::optional<MediaRunningTime> scopeAvailableAt)
{
    m_batchObservation.accountingIncomplete = true;
    if (error.kind ==
        MediaDatagramTransmitFailureKind::PartialSubmittedPrefix) {
        ++m_partialSubmittedFailures;
    } else if (error.kind ==
               MediaDatagramTransmitFailureKind::AmbiguousSubmittedPrefix) {
        ++m_ambiguousSubmittedFailures;
    }
    if ((error.kind ==
             MediaDatagramTransmitFailureKind::PartialSubmittedPrefix ||
         error.kind ==
             MediaDatagramTransmitFailureKind::AmbiguousSubmittedPrefix) &&
        error.submittedPrefixDatagrams != 0) {
        std::optional<std::uint64_t> submittedSequence;
        if (error.kind ==
            MediaDatagramTransmitFailureKind::PartialSubmittedPrefix) {
            submittedSequence =
                m_pendingBatch->m_datagrams[m_groupBegin].globalSequence();
        }
        if (error.kind == MediaDatagramTransmitFailureKind::PartialSubmittedPrefix) {
            m_batchObservation.observe(
                m_pendingBatch->m_datagrams[m_groupBegin].globalSequence(),
                m_groupNotBefore, submitStartedAt, submitCompletedAt,
                m_reservationObservation);
        }
        auto committed = recordSubmittedPrefix(
            static_cast<std::size_t>(error.submittedPrefixDatagrams),
            submitCompletedAt, scopeAvailableAt);
        const auto logSecondaryFailure = [](const char* operation,
                                             const ::media::ErrorInfo& secondary) noexcept {
            try {
                mediaGraphDiagnosticLog(
                    MediaGraphDiagnosticLevel::Summary,
                    MediaGraphDiagnosticPhase::RuntimeNode,
                    std::string("scheduled_datagram_sender secondary_submit_failure operation=") +
                        operation + " error=" + secondary.describe());
            } catch (...) {
                // Diagnostics must not replace the original transport failure.
            }
        };
        if (!committed) logSecondaryFailure("record_submitted_prefix", committed.error());
        if (submittedSequence) {
            auto paced = m_pacingController->markSubmitted(
                *submittedSequence, submitStartedAt, submitCompletedAt);
            if (!paced) logSecondaryFailure("mark_submitted", paced.error());
        }
    }
    return failTerminal(error.cause);
}

::media::Result<MediaNodeProcessResult>
MediaScheduledDatagramSenderNode::discardExpiredDatagram()
{
    auto waited = waitUntil(m_groupDeadline, MediaDatagramTimerPhase::LocalReservation);
    if (!waited) return failTerminal(waited.error());
    if (!waited.value() || m_generationPurge->pending()) return processWaiting();
    auto publication = m_clock->reserveCommit(*m_generation);
    if (!publication) {
        if (publication.error().code == ::media::ErrorCode::WouldBlock ||
            publication.error().code == ::media::ErrorCode::Cancelled)
            return processWaiting();
        return failTerminal(publication.error());
    }
    auto now = m_clock->now();
    if (!now) return failTerminal(now.error());
    auto cleared = m_session->discardUnsubmittedRetry();
    if (!cleared) return failTerminal(cleared.error());
    auto cancelled = m_pacingController->cancelReservation(*m_generation);
    if (!cancelled) return failTerminal(cancelled.error());
    m_scopeMember->withdraw();
    auto resolved = m_pendingBatch->m_commitSlice->resolvePrefix(1, now.value(), nullptr);
    if (!resolved) return failTerminal(resolved.error());
    resolveVideoFragment(m_pendingBatch->m_datagrams[m_nextDatagram].m_layout.mediaBoundary, false);
    ++m_deadlineMisses;
    ++m_nextDatagram;
    m_groupPacingReservation.reset();
    m_state = SubmitState::WaitReservation;
    return processProgress();
}

::media::Result<MediaNodeProcessResult>
MediaScheduledDatagramSenderNode::progressPendingBatch()
{
    bool sameInvocationRetry = false;
    while (m_pendingBatch) {
        if (m_generationPurge->pending()) return processWaiting();
        if (m_nextDatagram == m_pendingBatch->m_datagrams.size()) {
            m_completedBatchObservation = m_batchObservation;
            m_batchObservation = {};
            ++m_batches;
            m_pendingBatch.reset();
            m_nextDatagram = 0;
            m_state = SubmitState::WaitReservation;
            return processProgress();
        }

        if (m_state == SubmitState::DiscardExpired) return discardExpiredDatagram();
        if (m_state == SubmitState::WaitReservation) {
            {
                const auto& next = m_pendingBatch->m_datagrams[m_nextDatagram];
                if (m_reservationObservation.arbitration.generation != next.generation() ||
                    m_reservationObservation.arbitration.sequence != next.globalSequence()) {
                    const auto activationStartedAt = m_reservationObservation.activationStartedAt;
                    const auto activationCompletedAt = m_reservationObservation.activationCompletedAt;
                    m_reservationObservation = {};
                    m_reservationObservation.activationStartedAt = activationStartedAt;
                    m_reservationObservation.activationCompletedAt = activationCompletedAt;
                    m_reservationObservation.arbitration.generation = next.generation();
                    m_reservationObservation.arbitration.sequence = next.globalSequence();
                }
                auto& arbitration = m_reservationObservation.arbitration;
                arbitration.increment(arbitration.reservationPermits);
                m_reservationObservation.permitStartedAt = mediaDiagnosticMasterClockNow(*m_clock);
                auto publication = m_clock->reserveCommit(*m_generation);
                m_reservationObservation.permitCompletedAt = mediaDiagnosticMasterClockNow(*m_clock);
                if (!publication) {
                    if (publication.error().code == ::media::ErrorCode::Cancelled ||
                        publication.error().code == ::media::ErrorCode::WouldBlock) {
                        arbitration.increment(arbitration.reservationPermitRetries);
                        return processWaiting();
                    }
                    return failTerminal(publication.error());
                }
                auto begun = beginSubmitGroup();
                if (!begun) {
                    if (begun.error().code == ::media::ErrorCode::WouldBlock) return processWaiting();
                    return failTerminal(begun.error());
                }
                if (!begun.value()) {
                    ++m_expiryDecisions.reservation;
                    m_state = SubmitState::DiscardExpired;
                }
            }
            if (m_state == SubmitState::DiscardExpired) return discardExpiredDatagram();
            auto waited = waitUntil(m_groupNotBefore, MediaDatagramTimerPhase::LocalReservation);
            if (!waited) return failTerminal(waited.error());
            if (!waited.value() || m_generationPurge->pending()) return processWaiting();
            m_state = SubmitState::TrySubmit;
        }

        if (m_state == SubmitState::WaitWritableWithinOriginalDeadline) {
            auto now = m_clock->now();
            if (!now) return failTerminal(now.error());
            if (now.value() >= m_groupDeadline) {
                ++m_expiryDecisions.writable;
                m_state = SubmitState::DiscardExpired;
                continue;
            }
            auto remaining = m_groupDeadline.checkedSubtract(now.value());
            if (!remaining) return failTerminal(remaining.error());
            ++m_writableWaits;
            auto waited = m_session->waitWritable(
                m_groupEndpointId, now.value(), remaining.value(),
                m_generationPurge->waitStopToken());
            if (m_generationPurge->pending()) return processWaiting();
            if (!waited) return failTerminal(waited.error());
            if (waited.value() == MediaDatagramWritableWaitResult::EventsPending) {
                auto observedAt = m_clock->now();
                if (!observedAt) return failTerminal(observedAt.error());
                auto drained = m_session->drainAvailableEvents(observedAt.value());
                if (!drained) return failTerminal(drained.error());
                continue;
            }
            if (waited.value() == MediaDatagramWritableWaitResult::TimedOut) {
                ++m_expiryDecisions.writable;
                m_state = SubmitState::DiscardExpired;
                continue;
            }
            if (waited.value() == MediaDatagramWritableWaitResult::Stopped) {
                return failTerminal(::media::ErrorInfo::cancelled(
                    "scheduled datagram writability wait was stopped"));
            }
            m_state = SubmitState::TrySubmit;
        }

        if (m_state == SubmitState::TrySubmit) {
            auto now = m_clock->now();
            if (!now) return failTerminal(now.error());
            auto& arbitration = m_reservationObservation.arbitration;
            arbitration.enter(now.value(), sameInvocationRetry);
            sameInvocationRetry = false;
            if (now.value() < m_groupNotBefore) {
                return failTerminal(::media::ErrorInfo::internalError(
                    "scheduled datagram submit violated physical service spacing"));
            }
            if (now.value() > m_groupDeadline ||
                (now.value() == m_groupDeadline && m_groupDeadlineSubmitAttempted)) {
                ++m_expiryDecisions.beforeArbitration;
                m_state = SubmitState::DiscardExpired;
                continue;
            }
            m_groupDeadlineSubmitAttempted = now.value() == m_groupDeadline;
            const auto& physicalDatagram = m_pendingBatch->m_datagrams[m_groupBegin];
            const auto physicalWireBytes = static_cast<std::uint64_t>(physicalDatagram.bytes().size()) +
                m_wireOverheadBytes.at(physicalDatagram.endpointId());
            arbitration.increment(arbitration.scopeAttempts);
            auto acquired = m_scopeMember->tryAcquire(now.value(), physicalWireBytes, m_groupDeadline);
            if (!acquired) {
                m_reservationObservation.submitObservedAt = now.value();
                m_reservationObservation.logFailure("shared_service_acquire_failed",
                    physicalDatagram.generation(), physicalDatagram.endpointId(),
                    physicalDatagram.globalSequence(), physicalDatagram.canonicalRelease(),
                    physicalDatagram.canonicalDeadline(), physicalDatagram.protocolDeadlineObservation(),
                    acquired.error());
                return failTerminal(acquired.error());
            }
            if (acquired.value().deadlineInfeasible) {
                ++m_expiryDecisions.scopeInfeasible;
                m_state = SubmitState::DiscardExpired;
                continue;
            }
            if (!acquired.value().permit) {
                if (acquired.value().activeSubmission) arbitration.increment(arbitration.activeDenied);
                if (acquired.value().nonHead) arbitration.increment(arbitration.nonHeadDenied);
                if (acquired.value().beforeTheoreticalArrival) arbitration.increment(arbitration.tatDenied);
                arbitration.lastScopeDeniedAt = now.value();
                arbitration.lastScopeNotBefore = acquired.value().notBefore;
                arbitration.awaiting = MediaDatagramArbitrationObservation::Retry::Scope;
                if (acquired.value().beforeTheoreticalArrival &&
                    !acquired.value().activeSubmission && !acquired.value().nonHead) {
                    // No scope lock or submit permit crosses the cancellable
                    // timer wait. Every wake still rechecks time and arbitration.
                    auto waited = waitUntil(*acquired.value().notBefore, MediaDatagramTimerPhase::SharedScope);
                    if (!waited) return failTerminal(waited.error());
                    if (!waited.value() || m_generationPurge->pending()) return processWaiting();
                    sameInvocationRetry = true;
                    continue;
                }
                return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult{
                    MediaNodeProcessState::Waiting,
                    m_clock->deadlineWait(*acquired.value().notBefore,
                        MediaNodeDeadlineWakePolicy::InputOrDeadline)});
            }
            auto permit = std::move(*acquired.value().permit);
            arbitration.increment(arbitration.scopeGranted);
            arbitration.increment(arbitration.submitPermits);
            auto publication = m_clock->reserveCommit(*m_generation);
            if (!publication) {
                if (publication.error().code == ::media::ErrorCode::WouldBlock ||
                    publication.error().code == ::media::ErrorCode::Cancelled ||
                    m_generationPurge->pending()) {
                    arbitration.increment(arbitration.submitPermitRetries);
                    arbitration.awaiting = MediaDatagramArbitrationObservation::Retry::Permit;
                    return processWaiting();
                }
                return failTerminal(publication.error());
            }
            now = m_clock->now();
            if (!now) return failTerminal(now.error());
            if (now.value() > m_groupDeadline) {
                ++m_expiryDecisions.beforeSubmit;
                m_state = SubmitState::DiscardExpired;
                continue;
            }
            const bool retry = m_session->hasPendingRetry();
            permit.submissionStarted();
            auto submitted = retry
                ? m_session->retryPending(now.value())
                : m_session->trySubmitNew(m_groupEndpointId, {&m_submitEntry, 1}, now.value());
            auto physicalCompletedAt = m_clock->now();
            if (!physicalCompletedAt) {
                m_batchObservation.accountingIncomplete = true;
                permit.poison(physicalCompletedAt.error());
                return failTerminal(physicalCompletedAt.error());
            }
            std::uint64_t chargedWireBytes = 0;
            if (submitted && submitted.value() == MediaDatagramTransmitAttempt::Submitted)
                chargedWireBytes = physicalWireBytes;
            else if (!submitted &&
                     (submitted.error().submittedPrefixDatagrams != 0 ||
                      submitted.error().kind == MediaDatagramTransmitFailureKind::AmbiguousSubmittedPrefix))
                chargedWireBytes = physicalWireBytes;
            auto charged = permit.complete(chargedWireBytes, physicalCompletedAt.value());
            const auto scopeAvailableAt = charged ? charged.value() : std::nullopt;
            if (!submitted) {
                return failSubmit(
                    submitted.error(), now.value(), physicalCompletedAt.value(), scopeAvailableAt);
            }
            if (submitted.value() == MediaDatagramTransmitAttempt::WouldBlock) {
                if (!charged) return failTerminal(charged.error());
                ++m_wouldBlockEvents;
                m_batchObservedWouldBlock = true;
                m_state = SubmitState::WaitWritableWithinOriginalDeadline;
                continue;
            }
            if (submitted.value() != MediaDatagramTransmitAttempt::Submitted) {
                m_batchObservation.accountingIncomplete = true;
                if (!charged) return failTerminal(charged.error());
                return failTerminal(::media::ErrorInfo::internalError(
                    "scheduled datagram transport returned an unknown submit outcome"));
            }
            const auto submittedSequence =
                m_pendingBatch->m_datagrams[m_groupBegin].globalSequence();
            m_batchObservation.observe(submittedSequence, m_groupNotBefore,
                now.value(), physicalCompletedAt.value(), m_reservationObservation);
            if (physicalCompletedAt.value() > m_groupDeadline) {
                ++m_deadlineMisses;
                ++m_lateSubmittedDatagrams;
            }
            auto committed = recordSubmittedPrefix(
                1, physicalCompletedAt.value(), scopeAvailableAt);
            // The transport has confirmed submission. Retain its prefix even
            // when scope accounting failed, then preserve that original error.
            if (!charged || !committed) {
                m_batchObservation.accountingIncomplete = true;
                return failTerminal(!charged ? charged.error() : committed.error());
            }
            const auto previousMaximumLateness =
                m_pacingController->telemetry().maximumSubmitLatenessNanoseconds;
            auto paced = m_pacingController->markSubmitted(
                submittedSequence, now.value(), physicalCompletedAt.value());
            if (!paced) {
                m_reservationObservation.submitObservedAt = now.value();
                m_reservationObservation.logFailure("submitted_pacing_failed", physicalDatagram.generation(),
                    physicalDatagram.endpointId(), submittedSequence, physicalDatagram.canonicalRelease(),
                    physicalDatagram.canonicalDeadline(), physicalDatagram.protocolDeadlineObservation(), paced.error());
                m_batchObservation.accountingIncomplete = true;
                return failTerminal(paced.error());
            }
            m_batchObservation.account(submittedSequence, m_groupNotBefore,
                now.value(), physicalCompletedAt.value(), m_groupPacingReservation->serviceDuration);
            const auto& telemetry = m_pacingController->telemetry();
            if (telemetry.maximumSubmitLatenessNanoseconds != previousMaximumLateness &&
                telemetry.worstLateGlobalSequence == submittedSequence) {
                const auto& datagram = m_pendingBatch->m_datagrams[m_groupBegin];
                m_worstSuccessfulSubmit = MediaDatagramSuccessfulSubmitObservation{
                    datagram.generation(), datagram.endpointId(), submittedSequence,
                    telemetry.maximumSubmitLatenessNanoseconds,
                    datagram.canonicalRelease(), datagram.canonicalDeadline(),
                    datagram.protocolDeadlineObservation(), *m_groupPacingReservation,
                    m_groupReservedAt, now.value(), physicalCompletedAt.value(),
                    m_reservationObservation};
                m_worstSuccessfulSubmit->reservation.submitObservedAt = now.value();
            }
            m_state = SubmitState::WaitReservation;
        }
    }
    return processProgress();
}

void MediaScheduledDatagramSenderNode::emitDiagnostics(
    const char* stage) noexcept
{
    if (m_diagnosticsEmitted) return;
    m_diagnosticsEmitted = true;
    m_expiryDecisions.reservationExpiredBeforeBatchActivation.emitPending();
    m_expiryDecisions.reservationExpiredAfterBatchWouldBlock.emitPending();
    m_expiryDecisions.reservationExpiredAfterBatchActivation.emitPending();
    m_completedBatchObservation.log("last_completed");
    m_batchObservation.log("active");
    if (m_worstSuccessfulSubmit && m_pacingController)
        m_worstSuccessfulSubmit->log(m_pacingController->telemetry());
    try {
        std::ostringstream diagnostic;
        diagnostic << "scheduled_datagram_sender stage=" << stage;
        if (m_terminalFailure)
            diagnostic << " terminal_error=\"" << m_terminalFailure->describe() << "\"";
        diagnostic << " generation=" << m_generation.value_or(0)
                   << " service_scope=" << m_serviceScopeId
                   << " execution_mode="
                   << static_cast<int>(m_executionMode)
                   << " committed_batches=" << m_batches
                   << " committed_datagrams=" << m_datagrams
                   << " committed_payload_bytes=" << m_bytes
                   << " would_block=" << m_wouldBlockEvents
                   << " video_loss_recovery_requests=" << m_videoRecoveryRequests
                   << " writable_waits=" << m_writableWaits
                   << " deadline_misses=" << m_deadlineMisses
                   << " expired_unsubmitted_datagrams=" << (m_deadlineMisses - m_lateSubmittedDatagrams)
                   << " expiry_decisions_reservation=" << m_expiryDecisions.reservation
                   << " reservation_infeasible_at_release=" << m_expiryDecisions.reservationAlreadyInfeasibleAtRelease
                   << " reservation_expired_before_batch_activation=" << m_expiryDecisions.reservationExpiredBeforeBatchActivation.count
                   << " reservation_expired_after_batch_would_block=" << m_expiryDecisions.reservationExpiredAfterBatchWouldBlock.count
                   << " reservation_expired_after_batch_activation_without_would_block=" << m_expiryDecisions.reservationExpiredAfterBatchActivation.count
                   << " reservation_activation_time_unavailable=" << m_expiryDecisions.reservationActivationTimeUnavailable
                   << " expiry_decisions_writable=" << m_expiryDecisions.writable
                   << " expiry_decisions_before_arbitration=" << m_expiryDecisions.beforeArbitration
                   << " expiry_decisions_scope_infeasible=" << m_expiryDecisions.scopeInfeasible
                   << " expiry_decisions_before_submit=" << m_expiryDecisions.beforeSubmit
                   << " submitted_after_deadline=" << m_lateSubmittedDatagrams
                   << " pressure_failures=" << m_pressureFailures
                   << " partial_submitted_failures="
                   << m_partialSubmittedFailures
                   << " ambiguous_submitted_failures="
                   << m_ambiguousSubmittedFailures
                   << " ordered_queue_maximum_batches="
                   << m_maximumQueuedWireBatches
                   << " ordered_queue_maximum_datagrams="
                   << m_maximumQueuedWireDatagrams
                   << " ordered_queue_maximum_wire_bytes="
                   << m_maximumQueuedWireBytes
                   << " pacing_reserved="
                   << (m_pacingController
                           ? m_pacingController->telemetry().reservedDatagrams
                           : 0)
                   << " pacing_cancelled="
                   << (m_pacingController ? m_pacingController->telemetry().cancelledReservations : 0)
                   << " pacing_submitted="
                   << (m_pacingController
                           ? m_pacingController->telemetry().submittedDatagrams
                           : 0)
                   << " pacing_maximum_submit_lateness_ns="
                   << (m_pacingController
                           ? m_pacingController->telemetry()
                                 .maximumSubmitLatenessNanoseconds
                           : 0)
                   << " pacing_worst_late_global_sequence="
                   << (m_pacingController
                           ? m_pacingController->telemetry().worstLateGlobalSequence
                           : 0)
                   << " pacing_worst_success_sample_available="
                   << (m_worstSuccessfulSubmit && m_pacingController &&
                       m_worstSuccessfulSubmit->sequence == m_pacingController->telemetry().worstLateGlobalSequence &&
                       m_worstSuccessfulSubmit->pacingLatenessNs == m_pacingController->telemetry().maximumSubmitLatenessNanoseconds)
                   << " pacing_rate_adaptations="
                   << (m_pacingController
                           ? m_pacingController->telemetry().rateAdaptations
                           : 0)
                   << " pacing_capacity_limited_reservations="
                   << (m_pacingController
                           ? m_pacingController->telemetry()
                                 .capacityLimitedReservations
                           : 0)
                   << " pacing_maximum_wire_bytes_per_second="
                   << (m_pacingController
                           ? m_pacingController->telemetry()
                                 .maximumWireBytesPerSecond
                           : 0)
                   << " delivery_evidence=not_proven";
        if (m_serviceLedger) {
            const auto backlog = m_serviceLedger->snapshot();
            diagnostic
                << " backlog_cancelled_datagrams=" << backlog.cancelledDatagrams
                << " backlog_cancelled_wire_bytes=" << backlog.cancelledWireBytes
                << " backlog_current_datagrams=" << backlog.currentDatagrams
                << " backlog_current_wire_bytes=" << backlog.currentWireBytes
                << " backlog_high_water_datagrams=" << backlog.highWaterDatagrams
                << " backlog_high_water_wire_bytes=" << backlog.highWaterWireBytes
                << " backlog_max_residence_ns="
                << backlog.maximumResidenceNanoseconds
                << " last_materialized_sequence="
                << backlog.lastMaterializedSequence.value_or(0)
                << " last_scheduled_sequence="
                << backlog.lastScheduledSequence.value_or(0)
                << " last_submitted_sequence="
                << backlog.lastSubmittedSequence.value_or(0)
                << " last_committed_sequence="
                << backlog.lastCommittedSequence.value_or(0);
            if (backlog.lastSubmittedService) {
                const auto& service = *backlog.lastSubmittedService;
                diagnostic << " submitted_service_generation=" << service.generation
                           << " submitted_service_sequence=" << service.globalSequence
                           << " submitted_service_completed_ns=" << service.submittedAt.nanoseconds()
                           << " submitted_service_duration_ns=" << service.serviceDuration.nanoseconds();
                const auto available = service.serviceAvailableAt();
                if (available)
                    diagnostic << " submitted_service_available_ns=" << available.value().nanoseconds();
                else
                    diagnostic << " submitted_service_available=unavailable";
                if (service.scopeAvailableAt)
                    diagnostic << " submitted_scope_available_ns=" << service.scopeAvailableAt->nanoseconds();
                else
                    diagnostic << " submitted_scope_available=unavailable";
            } else {
                diagnostic << " submitted_service=absent";
            }
        }
        if (m_scopeArbiter) {
            const auto scope = m_scopeArbiter->snapshot();
            diagnostic << " shared_scope_charged_datagrams=" << scope.chargedDatagrams
                       << " shared_scope_charged_wire_bytes=" << scope.chargedWireBytes
                       << " shared_scope_waiting_members=" << scope.waitingMembers
                       << " shared_scope_failed=" << scope.failed;
        }
        if (m_session) {
            const auto& evidence = m_session->evidenceTelemetry();
            diagnostic << " evidence_submitted=" << evidence.submitted
                       << " evidence_timestamp_tracked="
                       << evidence.timestampTracked
                       << " evidence_timestamp_untracked="
                       << evidence.timestampUntracked
                       << " evidence_observed=" << evidence.observed
                       << " evidence_lost=" << evidence.lost
                       << " evidence_late=" << evidence.late
                       << " evidence_duplicate=" << evidence.duplicate
                       << " evidence_unmatched=" << evidence.unmatched
                       << " evidence_retired_pending=" << evidence.retiredPending
                       << " evidence_retired_drained=" << evidence.retiredDrained
                       << " evidence_sequence_uncertain=" << evidence.sequentialIdsUncertain
                       << " evidence_coverage_complete="
                       << (evidence.transmitTimestampCoverageComplete ? 1 : 0)
                       << " aggregate_effective_socket_bytes="
                       << m_session->effectiveSocketBytes();
            for (const auto endpointId : m_endpointIds) {
                const auto* capabilities = m_session->capabilities(endpointId);
                if (!capabilities) continue;
                diagnostic
                    << " endpoint_" << endpointId << "_target_effective_socket_bytes="
                    << capabilities->targetEffectiveSendBufferBytes
                    << " endpoint_" << endpointId << "_api_requested_socket_bytes="
                    << capabilities->apiRequestedSendBufferBytes
                    << " endpoint_" << endpointId << "_effective_socket_bytes="
                    << capabilities->effectiveSendBufferBytes
                    << " endpoint_" << endpointId << "_timestamp_source="
                    << static_cast<int>(capabilities->timestampSource)
                    << " endpoint_" << endpointId << "_committed_datagrams="
                    << m_endpointDatagrams[endpointId]
                    << " endpoint_" << endpointId << "_committed_payload_bytes="
                    << m_endpointBytes[endpointId];
            }
        }
        mediaGraphDiagnosticLog(
            MediaGraphDiagnosticLevel::State,
            MediaGraphDiagnosticPhase::RuntimeNode,
            diagnostic.str());
    } catch (...) {
    }
}

::media::Result<MediaNodeProcessResult>
MediaScheduledDatagramSenderNode::failTerminal(::media::ErrorInfo error)
{
    if (!m_terminalFailure) {
        m_terminalFailure = std::move(error);
        if (m_session && m_clock) {
            auto now = m_clock->now();
            if (now) m_session->abort(*m_terminalFailure, now.value());
        }
    }
    // Final evidence is sampled by finishExecution after owner-local close.
    return ::media::Result<MediaNodeProcessResult>::failure(*m_terminalFailure);
}

::media::Status MediaScheduledDatagramSenderNode::applyGenerationPurge(
    MediaGraphExecutionContext& context, const MediaAvGenerationPurge& purge)
{
    const bool supersedesUnpublished = (!m_session || m_session->suspended()) && m_completedPurge &&
        m_completedPurge->nextGeneration == purge.oldGeneration &&
        m_completedPurge->transitionSequence < purge.transitionSequence;
    if (m_generation && *m_generation != purge.oldGeneration && !supersedesUnpublished)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "sender purge differs from bound generation"));
    if (m_session && !m_session->suspended()) {
        auto now = m_clock->now();
        if (!now) return ::media::Status::failure(now.error());
        auto suspended = m_session->suspend(now.value());
        if (!suspended) return suspended;
    }
    if (m_serviceLedger) {
        auto cancelled = m_serviceLedger->authorizeGenerationPurge(purge);
        if (!cancelled) return cancelled;
    }
    if (m_pacingController && !supersedesUnpublished) {
        auto cancelled = m_pacingController->cancelReservation(purge.oldGeneration);
        if (!cancelled) return cancelled;
    }
    // Publication was revoked before this request. Drain the bounded channels
    // before acknowledging, so no older generation needs an unbounded history.
    const auto authorizedPurge = [&](std::uint64_t generation) -> const MediaAvGenerationPurge* {
        if (generation == purge.oldGeneration) return &purge;
        if (m_completedPurge && generation == m_completedPurge->oldGeneration)
            return &*m_completedPurge;
        return nullptr;
    };
    while (true) {
        auto input = tryPopInputOptional(context, "plan");
        if (!input) return ::media::Status::failure(input.error());
        if (!input.value()) break;
        if (const auto* control = dynamic_cast<const MediaControlBuffer*>(input.value()->get())) {
            if (control->controlKind() == MediaControlBufferKind::Abort)
                return ::media::Status::failure(::media::ErrorInfo::cancelled("sender plan aborted during purge"));
            if (control->controlKind() == MediaControlBufferKind::EndGeneration)
                return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                    "Sender plan input cannot carry a generation fence"));
            continue;
        }
        const auto* plan = dynamic_cast<const MediaDatagramTransportPlanBuffer*>(input.value()->get());
        const auto* authorized = plan ? authorizedPurge(plan->plan().shaping.generation()) : nullptr;
        if (!authorized || plan->plan().shaping.sessionKey() != m_plannedSession.value() ||
            plan->plan().shaping.serviceScope().scopeId != m_scopeArbiter->contract().scopeId ||
            !plan->globalSequence())
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument("sender queued plan is outside exact purge authorization"));
        auto cancelled = plan->globalSequence()->authorizeGenerationPurge(*authorized);
        if (!cancelled) return cancelled;
    }
    static constexpr std::array<std::string_view, 1> BatchPortNames{"batch"};
    while (true) {
        auto input = tryPopFirstInputWithChannelOptional(context, BatchPortNames);
        if (!input) return ::media::Status::failure(input.error());
        if (!input.value()) break;
        if (const auto* control = dynamic_cast<const MediaControlBuffer*>(input.value()->buffer.get())) {
            if (control->controlKind() == MediaControlBufferKind::Abort)
                return ::media::Status::failure(::media::ErrorInfo::cancelled("sender batch aborted during purge"));
            auto fence = mediaEndGeneration(input.value()->buffer);
            if (!fence) return ::media::Status::failure(fence.error());
            if (fence.value() && !authorizedPurge(*fence.value()))
                return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                    "Sender queued generation fence is outside exact purge authorization"));
            continue;
        }
        const auto* batch = dynamic_cast<const MediaWireDatagramBatchBuffer*>(input.value()->buffer.get());
        if (!batch || !authorizedPurge(batch->generation()) ||
            batch->sessionKey() != m_plannedSession.value() ||
            batch->serviceScopeId() != m_scopeArbiter->contract().scopeId)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument("sender queued batch is outside exact purge authorization"));
    }
    emitDiagnostics("generation_purged");
    m_batchObservation = {};
    m_completedBatchObservation = {};
    m_scopeMember.reset();
    m_serviceLedger.reset();
    // The output retains its sockets while waiting for a new activation.
    m_pendingBatch.reset();
    m_queuedWireBatches.clear();
    m_queuedWireDatagrams = 0;
    m_queuedWireBytes = 0;
    m_submitEntry = {};
    m_nextDatagram = 0;
    m_groupPacingReservation.reset();
    m_nextScheduledSequence.reset();
    m_state = SubmitState::WaitReservation;
    { std::lock_guard lock(m_videoReadyMutex); m_videoReadyEvidence.reset(); }
    m_completedPurge = purge;
    return ::media::Status::success();
}

::media::Result<MediaNodeProcessResult>
MediaScheduledDatagramSenderNode::process(MediaGraphExecutionContext& context)
{
    if (const auto purge = m_generationPurge->pending()) {
        auto result = applyGenerationPurge(context, *purge);
        auto completed = m_generationPurge->complete(*purge, result);
        if (!completed) return failTerminal(completed.error());
        if (!result) return failTerminal(result.error());
        return processProgress();
    }
    return FFmpegNodeRuntime::process(context);
}

::media::Result<MediaNodeProcessResult>
MediaScheduledDatagramSenderNode::onProcess(MediaGraphExecutionContext& context)
{
    if (m_terminalFailure) return failTerminal(*m_terminalFailure);
    if (m_pendingBatch) return progressPendingBatch();

    auto planInput = tryPopInputOptional(context, "plan");
    if (!planInput) return failTerminal(planInput.error());
    if (planInput.value()) {
        if (const auto* control = dynamic_cast<const MediaControlBuffer*>(
                planInput.value()->get())) {
            if (control->controlKind() == MediaControlBufferKind::EndGeneration)
                return failTerminal(::media::ErrorInfo::invalidArgument(
                    "Sender plan input cannot carry a generation fence"));
            if (control->controlKind() == MediaControlBufferKind::Abort) {
                return failTerminal(::media::ErrorInfo::cancelled(
                    "scheduled datagram sender plan was aborted"));
            }
        } else {
            const auto* plan = dynamic_cast<const MediaDatagramTransportPlanBuffer*>(
                planInput.value()->get());
            if (!plan) return failTerminal(::media::ErrorInfo::invalidArgument(
                "scheduled datagram sender requires an activated transport plan"));
            if (m_completedPurge && plan->plan().shaping.generation() == m_completedPurge->oldGeneration &&
                plan->plan().shaping.sessionKey() == m_plannedSession.value()) return processProgress();
            auto bound = bindPlan(*plan);
            if (!bound) return failTerminal(bound.error());
        }
    }
    if (!m_session || m_session->suspended()) {
        const auto* channel = context.findInputChannel(nodeId(), "plan");
        if (channel && channel->drained()) {
            return failTerminal(::media::ErrorInfo::notInitialized(
                "scheduled datagram sender plan input closed before activation"));
        }
        return processWaiting();
    }

    auto activated = activateNextWireBatch();
    if (!activated) {
        if (activated.error().code == ::media::ErrorCode::WouldBlock) return processWaiting();
        return failTerminal(activated.error());
    }
    if (activated.value()) return progressPendingBatch();

    static constexpr std::array<std::string_view, 1> BatchPortNames{"batch"};
    auto batchInput = tryPopFirstInputWithChannelOptional(
        context, BatchPortNames);
    if (!batchInput) return failTerminal(batchInput.error());
    if (!batchInput.value()) {
        if (!allBatchInputsDrained(context)) return processWaiting();
        if (!m_queuedWireBatches.empty()) {
            return failTerminal(::media::ErrorInfo::internalError(
                "common pacing sender inputs closed with a global sequence gap"));
        }
        auto completed = finishExecution(context);
        return completed ? processFinished() : failTerminal(completed.error());
    }
    if (const auto* control = dynamic_cast<const MediaControlBuffer*>(
            batchInput.value()->buffer.get())) {
        if (control->controlKind() == MediaControlBufferKind::Abort) {
            return failTerminal(::media::ErrorInfo::cancelled(
                "scheduled datagram sender received abort"));
        }
        if (control->controlKind() == MediaControlBufferKind::EndGeneration) {
            auto fence = mediaEndGeneration(batchInput.value()->buffer);
            if (!fence) return failTerminal(fence.error());
            const auto generation = *fence.value();
            if (m_completedPurge && generation <= m_completedPurge->oldGeneration)
                return processProgress();
            auto* authority = dynamic_cast<MediaAvProtocolOutputRuntimeAuthority*>(m_clock.get());
            if (!authority || !m_serviceLedger || m_generation != generation ||
                context.inputChannels(nodeId()).size() != 2)
                return failTerminal(::media::ErrorInfo::invalidArgument(
                    "Sender generation fence requires the active generation and a single ordered batch input"));
            const auto ledger = m_serviceLedger->snapshot();
            if (ledger.generation != generation || ledger.poisoned || ledger.reservationActive ||
                ledger.cancelledDatagrams || ledger.currentDatagrams || ledger.currentWireBytes ||
                ledger.lastCommittedSequence != ledger.lastMaterializedSequence ||
                !m_queuedWireBatches.empty())
                return failTerminal(::media::ErrorInfo::invalidArgument(
                    "Sender generation fence reached before all materialized datagrams were resolved"));
            auto completed = authority->completeSubmittedSourceDrain(generation);
            if (!completed) return failTerminal(completed.error());
        }
        return processProgress();
    }
    auto batch = std::dynamic_pointer_cast<MediaWireDatagramBatchBuffer>(
        batchInput.value()->buffer);
    if (batch && m_completedPurge &&
        batch->generation() == m_completedPurge->oldGeneration &&
        batch->sessionKey() == m_plannedSession.value() &&
        batch->serviceScopeId() == m_serviceScopeId) return processProgress();
    if (!batch || batch->sessionKey() != m_plannedSession.value() ||
        batch->serviceScopeId() != m_serviceScopeId || !m_generation ||
        batch->generation() != *m_generation || batch->m_datagrams.empty()) {
        return failTerminal(::media::ErrorInfo::invalidArgument(
            "scheduled datagram sender received a batch outside the active service scope"));
    }
    auto telemetry = preflightBatchTelemetry(*batch);
    if (!telemetry) return failTerminal(telemetry.error());
    auto queued = enqueueWireBatch(std::move(batch));
    if (!queued) return failTerminal(queued.error());
    activated = activateNextWireBatch();
    if (!activated) {
        if (activated.error().code == ::media::ErrorCode::WouldBlock) return processWaiting();
        return failTerminal(activated.error());
    }
    return activated.value() ? progressPendingBatch() : processProgress();
}

::media::Status MediaScheduledDatagramSenderNode::finishExecution(
    MediaGraphExecutionContext&) noexcept
{
    m_scopeMember.reset();
    if (!m_session) return ::media::Status::success();
    auto now = m_clock->now();
    ::media::Status completed = now
        ? m_session->close(now.value())
        : ::media::Status::failure(mediaCleanupError(now.error()));
    if (!completed && !m_terminalFailure) m_terminalFailure = mediaCleanupError(completed.error());
    emitDiagnostics(m_terminalFailure ? "failed" : "finished");
    // Evidence and adapter shutdown above run on the same thread that bound
    // and submitted this session. Controller reclamation only sees null.
    m_session.reset();
    m_pendingBatch.reset();
    m_queuedWireBatches.clear();
    m_queuedWireDatagrams = 0;
    m_queuedWireBytes = 0;
    return completed;
}

::media::Status MediaScheduledDatagramSenderNode::stop(
    MediaGraphExecutionContext& context)
{
    m_generationPurge->stop();
    m_wakeup.interrupt();
    // Sequential execution has no worker-exit hook; its owner reaches stop
    // directly. For worker execution the session was already closed there.
    auto completed = finishExecution(context);
    auto base = FFmpegNodeRuntime::stop(context);
    return completed ? base : completed;
}

void MediaScheduledDatagramSenderNode::interrupt(
    MediaGraphExecutionContext&) noexcept
{
    m_generationPurge->stop();
    m_wakeup.interrupt();
}

void MediaScheduledDatagramSenderNode::abort(
    MediaGraphExecutionContext& context) noexcept
{
    interrupt(context);
    if (!m_terminalFailure) {
        auto cause = mediaCleanupError(::media::ErrorCode::Cancelled,
            "scheduled datagram sender was aborted", 0);
        m_terminalFailure = std::move(cause);
    }
    auto completed = finishExecution(context);
    if (!completed && !m_terminalFailure) m_terminalFailure = mediaCleanupError(completed.error());
    emitDiagnostics("aborted");
    FFmpegNodeRuntime::abort(context);
}

} // namespace media::ffmpeg::graph
