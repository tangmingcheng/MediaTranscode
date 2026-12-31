#pragma once

#include "internal/graph/nodes/FFmpegNodeRuntime.h"
#include "internal/graph/sync/MediaOwnerThreadGenerationPurge.h"
#include "internal/graph/sync/MediaRtpIngressFrontiers.h"
#include "internal/graph/sync/MediaAvSourceDrain.h"
#include "internal/graph/protocol/rtp/MediaRtpInputProtocolSession.h"
#include "internal/graph/protocol/rtp/MediaRtpDepacketizer.h"
#include "internal/graph/protocol/rtp/MediaRtpReorderBuffer.h"
#include "internal/graph/protocol/rtp/MediaRtpVideoIngressTimeline.h"
#include "internal/graph/protocol/rtp/MediaRtpUdpTransport.h"
#include "internal/graph/planner/realtime/MediaPreparedRealtimeInput.h"
#include "internal/graph/planner/realtime/MediaPreparedRtpAccessUnitEnvelope.h"
#include "internal/graph/runtime/buffer/MediaRawRtpPreparedInputBuffer.h"
#include "internal/graph/runtime/resource/MediaGraphPayloadReservation.h"
#include "internal/graph/protocol/rtp/ingress/MediaRtpIngressBatch.h"

#include <deque>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace media::ffmpeg::graph {

class MediaAvSyncGroupRuntime;
class MediaPreparedRtpSourceSession;

class RawRtpInputNode final : public FFmpegNodeRuntime {
public:
    RawRtpInputNode(MediaNodeId nodeId,
                    std::optional<MediaRtpIngressBinding> ingressBinding);
    RawRtpInputNode(MediaNodeId nodeId,
                    MediaPreparedRealtimeInput prepared,
                    std::optional<MediaRtpIngressBinding> ingressBinding);
    ::media::Result<MediaNodeProcessResult> process(MediaGraphExecutionContext& context) override;
    std::string_view generationPurgeIdentity() const noexcept;
    std::shared_ptr<MediaAvGenerationPurgeTarget> generationPurgeTarget() const noexcept;
    ::media::Status bindPreparedSession(std::shared_ptr<MediaPreparedRtpSourceSession> source);
    static MediaNodeKind staticKind() noexcept;

protected:
    ::media::Status start(MediaGraphExecutionContext& context) override;
    ::media::Result<MediaNodeProcessResult> onProcess(MediaGraphExecutionContext& context) override;
    ::media::Result<MediaOutputCommitReservation> reserveOutputCommit(const MediaBufferRef& buffer) const override;
    ::media::Status stop(MediaGraphExecutionContext& context) override;
    void interrupt(MediaGraphExecutionContext& context) noexcept override;
    void abort(MediaGraphExecutionContext& context) noexcept override;

private:
    ::media::Status prepareReceiver(MediaGraphExecutionContext& context);
    ::media::Status processRtp(MediaGraphExecutionContext& context,
                               std::span<const std::uint8_t> datagram,
                               std::int64_t observedAtNs,
                               const MediaPreparedRtpDatagramOwner* replay);
    ::media::Status processRtcp(MediaGraphExecutionContext& context,
                                std::span<const std::uint8_t> datagram,
                                std::int64_t observedAtNs);
    ::media::Status drainPendingRtpItems(
        MediaGraphExecutionContext& context);
    ::media::Status processPendingRtpPacket(
        MediaGraphExecutionContext& context,
        const MediaRtpPacket& packet);
    ::media::Status publishClockObservation(MediaGraphExecutionContext& context,
        MediaRtpPreparedClockObservation prepared, std::int64_t evaluationAtNs, const MediaRtpDiscontinuity* discontinuity);
    ::media::Status queueClockEvidence(MediaGraphExecutionContext& context,
                                       std::int64_t observedAtNs);
    ::media::Status queueClockTransition(MediaGraphExecutionContext& context,
                                         std::int64_t observedAtNs);
    void discardUnassembledPackets() noexcept;
    bool sharedRtpDrainEnabled() const noexcept;
    bool orderedRtpDrainEnabled() const noexcept;
    ::media::Status retireMember(MediaGraphExecutionContext& context, const MediaAvSourceDrainMember& member);
    ::media::Status filterCandidates(std::uint64_t key, std::uint32_t previous);
    ::media::Status retainProbationDatagram(const MediaRtpIngressBatchEntry& entry,
        const MediaPreparedRawRtpReplayDatagram* replay);
    ::media::Status releaseSuccessor(std::uint64_t retentionKey);
    ::media::Result<std::optional<std::int64_t>> sealingWatermark(const MediaAvSourceDrainMember& member);
    ::media::Status advanceRtpTimers(MediaGraphExecutionContext& context, std::int64_t throughNs,
        std::optional<MediaRtpUdpChannel> observedChannel);
    std::optional<MediaRtpClosedClockMember> closedClockMember() const;
    ::media::Result<bool> sealSharedRtpInput(MediaGraphExecutionContext& context);
    ::media::Result<bool> beginRtpDeparture(const MediaRtpSenderDeparture& departure);
    ::media::Result<bool> sealDecoderInput(MediaGraphExecutionContext& context);
    enum class IngressDisposition { Process, Consumed, Retry };
    ::media::Result<IngressDisposition> prepareIngress(MediaGraphExecutionContext& context,
        const MediaRtpIngressBatchEntry& entry, const MediaPreparedRawRtpReplayDatagram* replay);
    ::media::Result<IngressDisposition> routeClosingIngress(const MediaRtpIngressBatchEntry& entry,
        const MediaPreparedRawRtpReplayDatagram* replay, const MediaRtpClosedClockMember& member,
        std::uint64_t retentionKey);
    std::int64_t m_plannedReorderDelayNs = 0;
    void resetState() noexcept;
    void logIngressBatchTelemetry() const;
    std::uint64_t nextIngressSequence() noexcept;

    const std::optional<MediaRtpIngressBinding> m_ingressBinding;
    std::shared_ptr<MediaOwnerThreadGenerationPurge> m_ownerPurge;
    std::shared_ptr<MediaAvSyncGroupRuntime> m_syncGroup;
    MediaRtpUdpTransport m_transport;
    MediaPreparedRealtimeInput m_prepared;
    std::shared_ptr<MediaRawRtpPreparedInputBuffer> m_preparedReceiver;
    std::shared_ptr<MediaPreparedRtpSourceSession> m_preparedSource;
    MediaBufferRef m_preparedPendingPacket;
    bool m_generationEnded = false;
    std::optional<MediaAvSourceDrainMember> m_sealedSharedMember;
    struct DecoderDrain {
        MediaAvSourceDrainMember member;
        std::uint64_t retentionKey;
    };
    std::optional<DecoderDrain> m_decoderDrain;
    struct DepartureWait {
        std::uint64_t generation;
        std::uint32_t source;
        std::int64_t deadlineNs;
        bool confirmed;
    };
    std::uint64_t m_discardedCandidateDatagrams = 0;
    bool m_replanOnIdentityChange = false;
    std::optional<DepartureWait> m_departureWait;
    std::optional<std::int64_t> m_successorDeadline;
    std::optional<std::int64_t> candidateDeadline() const noexcept;
    ::media::Status retainBeforeDeparture(std::uint32_t source, std::uint32_t successor, std::optional<std::uint16_t> sequence,
        const MediaRtpIngressBatchEntry& entry, const MediaPreparedRtpDatagramOwner* replay);
    ::media::Status checkDepartureWait(std::int64_t atNs, bool idle);
    std::optional<std::uint32_t> m_closingSuccessorSsrc;
    std::optional<std::uint32_t> m_retiredSsrc;
    std::int64_t m_retiredCutoffNs = 0;
    // A retained compound can still name the predecessor of the closing member.
    std::optional<std::uint32_t> m_retiredBeforeDrain;
    std::vector<std::uint8_t> m_reportedDeparture;
    std::int64_t m_reportedDepartureObservedNs = 0;
    std::uint64_t m_duplicateDepartures = 0;
    bool m_awaitingSuccessor = false;
    std::optional<MediaPreparedRawRtpReplayDatagram> m_pendingReplay;
    std::optional<MediaRtpIngressBatch> m_runtimeIngressBatch;
    std::size_t m_runtimeIngressBatchIndex = 0;
    bool m_runtimeBatchMediaRetired = false;
    std::uint64_t m_runtimeIngressBatches = 0;
    std::uint64_t m_runtimeIngressDatagrams = 0;
    std::uint64_t m_runtimeIngressBytes = 0;
    std::size_t m_runtimeIngressMaximumBatchDatagrams = 0;
    std::size_t m_runtimeIngressMaximumBatchBytes = 0;
    std::unique_ptr<MediaRtpInputProtocolSession> m_protocol;
    MediaRtpDepacketizerConfig m_config;
    std::optional<MediaRtpVideoIngressTimeline> m_videoTimeline;
    MediaPreparedRtpAccessUnitEnvelope m_accessUnitEnvelope;
    std::vector<MediaGraphPayloadReservation> m_pendingPayloadReservations;
    MediaBufferRef m_streamSnapshot;
    std::deque<MediaBufferRef> m_packets;
    std::deque<std::pair<std::string, MediaBufferRef>> m_events;
    bool m_initialized = false;
    bool m_requiresPreparedInput = false;
    std::optional<std::int64_t> m_decoderFrameTicks;
    bool m_formatEmitted = false;
    bool m_keyTraceEmitted = false;
    int m_cancellableReadTimeoutMs = 0;
    std::uint64_t m_nextIngressSequence = 1;
};

} // namespace media::ffmpeg::graph
