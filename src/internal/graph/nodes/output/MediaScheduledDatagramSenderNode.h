#pragma once

#include "internal/graph/nodes/FFmpegNodeRuntime.h"
#include "internal/graph/diagnostics/MediaDatagramReservationObservation.h"
#include "internal/graph/diagnostics/MediaDatagramBatchObservation.h"
#include "internal/graph/diagnostics/MediaDatagramSuccessfulSubmitObservation.h"
#include "internal/graph/sync/MediaOwnerThreadGenerationPurge.h"
#include "internal/graph/runtime/diagnostics/MediaVideoOutputReadyEvidence.h"
#include "internal/graph/protocol/MediaProtocolOutputRuntimeAuthority.h"
#include "internal/graph/runtime/network/MediaDatagramPacingController.h"
#include "internal/graph/planner/realtime/MediaDatagramPacingRatePlanner.h"
#include "internal/graph/runtime/network/MediaDatagramServiceScopeArbiter.h"
#include "internal/graph/runtime/network/MediaDatagramTransmitSession.h"
#include "internal/graph/runtime/threading/MediaNodeWakeup.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <unordered_map>
#include <vector>

namespace media::ffmpeg::graph {

class MediaDatagramTransportPlanBuffer;
class MediaWireDatagramBatchBuffer;
class MediaWireGlobalSequenceState;
enum class MediaWireMediaBoundary : std::uint8_t;

struct MediaScheduledDatagramSenderNodeDependencies final {
    std::shared_ptr<MediaProtocolOutputRuntimeAuthority> clock;
    std::unique_ptr<MediaDatagramTransmitPortFactory> portFactory;
};

class MediaScheduledDatagramSenderNode final : public FFmpegNodeRuntime {
public:
    ~MediaScheduledDatagramSenderNode() override;
    static ::media::Result<std::unique_ptr<MediaScheduledDatagramSenderNode>>
    create(MediaNodeId nodeId,
           MediaProtocolOutputSessionKey plannedSession,
           MediaTranscodeStreamSet streamSet,
           MediaScheduledDatagramSenderNodeDependencies dependencies);

    static MediaNodeKind staticKind() noexcept;
    static constexpr std::string_view generationPurgeIdentity() noexcept
    { return "datagram_sender_generation_state"; }
    std::shared_ptr<MediaAvGenerationPurgeTarget> generationPurgeTarget() const noexcept
    { return m_generationPurge; }
    ::media::Result<MediaNodeProcessResult> process(MediaGraphExecutionContext& context) override;
    ::media::Status bindVideoRecovery(std::shared_ptr<std::atomic_bool> request);
    ::media::Status bindServiceScopeArbiter(std::shared_ptr<MediaDatagramServiceScopeArbiter> arbiter);
    const std::shared_ptr<MediaDatagramServiceScopeArbiter>& serviceScopeArbiter() const noexcept { return m_scopeArbiter; }
    std::optional<MediaVideoOutputReadyEvidence> videoReadyEvidence() const noexcept;
    ::media::Status start(MediaGraphExecutionContext& context) override;
    ::media::Status finishExecution(MediaGraphExecutionContext& context) noexcept override;
    ::media::Status stop(MediaGraphExecutionContext& context) override;
    void abort(MediaGraphExecutionContext& context) noexcept override;

protected:
    ::media::Result<MediaNodeProcessResult> onProcess(
        MediaGraphExecutionContext& context) override;
    void interrupt(MediaGraphExecutionContext& context) noexcept override;

private:
    enum class SubmitState {
        DiscardExpired,
        WaitReservation,
        TrySubmit,
        WaitWritableWithinOriginalDeadline
    };

    MediaScheduledDatagramSenderNode(
        MediaNodeId nodeId,
        MediaProtocolOutputSessionKey plannedSession,
        MediaTranscodeStreamSet streamSet,
        MediaScheduledDatagramSenderNodeDependencies dependencies) noexcept;

    ::media::Status validatePorts(MediaGraphExecutionContext& context) const;
    ::media::Status bindPlan(const MediaDatagramTransportPlanBuffer& plan);
    ::media::Result<MediaNodeProcessResult> progressPendingBatch();
    ::media::Result<bool> waitUntil(MediaRunningTime deadline, MediaDatagramTimerPhase phase);
    ::media::Result<bool> beginSubmitGroup();
    ::media::Result<MediaNodeProcessResult> discardExpiredDatagram();
    ::media::Status preflightBatchTelemetry(
        const MediaWireDatagramBatchBuffer& batch) const;
    ::media::Status enqueueWireBatch(
        std::shared_ptr<MediaWireDatagramBatchBuffer> batch);
    ::media::Result<bool> activateNextWireBatch();
    bool allBatchInputsDrained(
        MediaGraphExecutionContext& context) const noexcept;
    bool resolveVideoFragment(MediaWireMediaBoundary boundary, bool submitted) noexcept;
    ::media::Status recordSubmittedPrefix(
        std::size_t count,
        MediaRunningTime submitCompletedAt,
        std::optional<MediaRunningTime> scopeAvailableAt);
    ::media::Result<MediaNodeProcessResult> failSubmit(
        const MediaDatagramTransmitError& error,
        MediaRunningTime submitStartedAt,
        MediaRunningTime submitCompletedAt,
        std::optional<MediaRunningTime> scopeAvailableAt);
    ::media::Result<MediaNodeProcessResult> failTerminal(::media::ErrorInfo error);
    void emitDiagnostics(const char* stage) noexcept;

    ::media::Status applyGenerationPurge(MediaGraphExecutionContext& context, const MediaAvGenerationPurge& purge);
    std::shared_ptr<MediaOwnerThreadGenerationPurge> m_generationPurge;
    std::optional<MediaAvGenerationPurge> m_completedPurge;
    MediaProtocolOutputSessionKey m_plannedSession;
    MediaTranscodeStreamSet m_streamSet;
    std::shared_ptr<MediaProtocolOutputRuntimeAuthority> m_clock;
    std::unique_ptr<MediaDatagramTransmitPortFactory> m_portFactory;
    std::unique_ptr<MediaDatagramPacingController> m_pacingController;
    std::shared_ptr<MediaDatagramServiceScopeArbiter> m_scopeArbiter;
    std::shared_ptr<MediaDatagramServiceScopeArbiter::Member> m_scopeMember;
    std::shared_ptr<MediaNodeWakeup> m_scopeWakeup;
    std::unique_ptr<MediaDatagramTransmitSession> m_session;
    std::shared_ptr<MediaWireGlobalSequenceState> m_serviceLedger;
    std::shared_ptr<MediaWireDatagramBatchBuffer> m_pendingBatch;
    MediaDatagramReservationObservation m_reservationObservation;
    MediaDatagramBatchObservation m_batchObservation;
    MediaDatagramBatchObservation m_completedBatchObservation;
    std::optional<MediaDatagramSuccessfulSubmitObservation> m_worstSuccessfulSubmit;
    MediaNodeWakeup m_wakeup;
    std::optional<std::uint64_t> m_generation;
    std::string m_serviceScopeId;
    MediaDatagramTransmitExecutionMode m_executionMode =
        MediaDatagramTransmitExecutionMode::UserspaceNonblocking;
    std::unordered_map<std::uint64_t, std::uint64_t> m_wireOverheadBytes;
    std::unordered_map<std::uint64_t, std::uint64_t> m_endpointDatagrams;
    std::unordered_map<std::uint64_t, std::uint64_t> m_endpointBytes;
    std::vector<std::uint64_t> m_endpointIds;
    MediaDatagramTransmitJobEntry m_submitEntry{};
    struct QueuedWireBatch final {
        std::uint64_t firstGlobalSequence;
        std::uint64_t lastGlobalSequence;
        std::uint64_t wireBytes;
        std::shared_ptr<MediaWireDatagramBatchBuffer> batch;
    };
    std::vector<QueuedWireBatch> m_queuedWireBatches;
    std::uint64_t m_burstWireBytes = 0;
    std::uint64_t m_maximumBatchDatagrams = 0;
    std::uint64_t m_maximumBatchBytes = 0;
    std::uint64_t m_maximumBacklogDatagrams = 0;
    std::uint64_t m_maximumBacklogBytes = 0;
    std::uint64_t m_queuedWireDatagrams = 0;
    std::uint64_t m_queuedWireBytes = 0;
    std::uint64_t m_maximumQueuedWireBatches = 0;
    std::uint64_t m_maximumQueuedWireDatagrams = 0;
    std::uint64_t m_maximumQueuedWireBytes = 0;
    std::optional<std::uint64_t> m_nextScheduledSequence;
    SubmitState m_state = SubmitState::WaitReservation;
    std::size_t m_nextDatagram = 0;
    std::size_t m_groupBegin = 0;
    std::uint64_t m_groupEndpointId = 0;
    std::optional<MediaDatagramPacingReservation> m_groupPacingReservation;
    std::optional<MediaDatagramScopeWaitBudget> m_scopeWaitBudget;
    std::uint64_t m_activeScopeWaits = 0;
    MediaRunningTime m_groupReservedAt = MediaRunningTime::fromNanoseconds(0);
    MediaRunningTime m_groupNotBefore = MediaRunningTime::fromNanoseconds(0);
    MediaRunningTime m_groupDeadline = MediaRunningTime::fromNanoseconds(0);
    bool m_groupDeadlineSubmitAttempted = false;
    std::optional<::media::ErrorInfo> m_terminalFailure;
    std::uint64_t m_batches = 0;
    std::uint64_t m_datagrams = 0;
    std::uint64_t m_bytes = 0;
    std::uint64_t m_wouldBlockEvents = 0;
    std::uint64_t m_writableWaits = 0;
    enum class RecoveryState { Healthy, AwaitingService, Requested };
    std::shared_ptr<std::atomic_bool> m_videoRecovery;
    RecoveryState m_recoveryState = RecoveryState::Healthy;
    std::uint64_t m_videoRecoveryRequests = 0;
    bool m_randomAccessPrefixSubmitted = false;
    std::uint64_t m_lateSubmittedDatagrams = 0;
    bool m_batchObservedWouldBlock = false;
    struct ExpiryDecisions {
        std::uint64_t reservationAlreadyInfeasibleAtRelease = 0;
        std::uint64_t reservationExpiredBeforeBatchActivation = 0;
        std::uint64_t reservationExpiredAfterBatchWouldBlock = 0;
        std::uint64_t reservationExpiredAfterBatchActivation = 0;
        std::uint64_t reservationActivationTimeUnavailable = 0;
        std::uint64_t reservation = 0;
        std::uint64_t writable = 0;
        std::uint64_t beforeArbitration = 0;
        std::uint64_t scopeInfeasible = 0;
        std::uint64_t beforeSubmit = 0;
    } m_expiryDecisions;
    std::uint64_t m_deadlineMisses = 0;
    std::uint64_t m_pressureFailures = 0;
    std::uint64_t m_partialSubmittedFailures = 0;
    std::uint64_t m_ambiguousSubmittedFailures = 0;
    bool m_diagnosticsEmitted = false;
    mutable std::mutex m_videoReadyMutex;
    std::optional<MediaVideoOutputReadyEvidence> m_videoReadyEvidence;
};

} // namespace media::ffmpeg::graph
