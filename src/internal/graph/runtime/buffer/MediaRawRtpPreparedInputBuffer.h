#pragma once

#include "internal/graph/protocol/rtp/MediaRtpUdpTransport.h"
#include "internal/graph/protocol/rtp/MediaRtpVideoSignalingFacts.h"
#include "internal/graph/runtime/buffer/MediaBuffer.h"
#include "internal/graph/runtime/resource/MediaPreparationBackingOwner.h"
#include "internal/graph/runtime/resource/MediaThreadAllocationGeometry.h"
#include "internal/graph/runtime/storage/MediaFixedCapacityStorage.h"
#include "internal/graph/runtime/buffer/MediaRawRtpPreparedByteBudget.h"
#include "internal/graph/runtime/buffer/MediaRawRtpProbeLease.h"
#include "internal/graph/runtime/buffer/MediaPreparedRtpDatagramStorage.h"
#include "internal/graph/runtime/buffer/MediaRawRtpPreparedReplayClock.h"
#include "internal/graph/planner/realtime/MediaRtpIngressObservationCollector.h"
#include "internal/graph/planner/realtime/MediaRtpIngressPlan.h"
#include "internal/graph/planner/realtime/MediaPreparedRtpIngressSnapshot.h"
#include "internal/graph/protocol/rtp/ingress/MediaRtpIngressReceiver.h"
#include "internal/graph/sync/MediaAvSourceDrain.h"
#include "media_transcode/Result.h"

#include <array>
#include <deque>
#include <chrono>
#include <cstdint>
#include <condition_variable>
#include <memory>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace media::ffmpeg::graph {

struct MediaPreparedRawRtpReplayDatagram final {
    MediaPreparedRtpDatagramOwner storage;
    std::int64_t observedAtNs;
};

struct MediaPreparedRawRtpIdentity final {
    MediaStreamKind streamKind;
    std::string codecName;
    std::uint8_t payloadType;
    int clockRate;
};

struct MediaPreparedRawRtpInput final {
    // The resource owner outlives even empty containers and transport scratch.
    std::shared_ptr<MediaRawRtpPreparedByteBudget> byteBudget;
    MediaRtpUdpTransport transport;
    MediaFixedCapacityStorage<MediaPreparedRtpDatagramOwner> datagrams;
    MediaPreparedRawRtpIdentity identity;
    std::optional<MediaDetectedRtpVideoSignaling> videoSignaling;
    std::shared_ptr<MediaRawRtpPreparedReplayClock> replayClock;
    std::shared_ptr<MediaRtpIngressObservationCollector> ingressObservation;
    std::array<MediaRtpReceiveGeometry, 2> receiveGeometries;
    int captureReadTimeoutMs = 0;
    std::uint64_t ingressFrontier = 0;
};

struct MediaPreparedRawRtpReplayInfo final {
    MediaPreparedRawRtpIdentity identity;
    std::optional<MediaDetectedRtpVideoSignaling> videoSignaling;
    std::size_t rtpDatagrams = 0;
    std::size_t rtcpDatagrams = 0;
    std::int64_t arrivalSpanMilliseconds = 0;
    std::int64_t replayOffsetMilliseconds = 0;
};

class MediaRawRtpPreparedInputBuffer final : public MediaBuffer, public MediaRtpDrainWakeup {
    class ConstructionKey final {
        friend class MediaRawRtpPreparedInputBuffer;
        ConstructionKey() = default;
    };
public:
    MediaRawRtpPreparedInputBuffer(ConstructionKey, MediaPreparationBackingOwner workerBacking,
        MediaPreparedRawRtpInput prepared);
    static ::media::Result<std::size_t> workerStorageBytes();
    ~MediaRawRtpPreparedInputBuffer() override;

    static ::media::Result<std::shared_ptr<MediaRawRtpPreparedInputBuffer>>
    create(MediaPreparedRawRtpInput prepared);

    MediaBufferType type() const noexcept override;
    ::media::Status startPreflightCapture();
    ::media::Result<MediaRawRtpProbeLease> acquireProbeLease(
        const std::shared_ptr<const MediaRawRtpPreparedInputBuffer>& owner) const;
    ::media::Status waitForProbeData(std::uint64_t previousIngressFrontier,
        std::chrono::steady_clock::time_point deadline,
        std::stop_token stopToken);
    ::media::Result<MediaPreparedRawRtpReplayInfo> beginReplay();
    ::media::Status beginContinuousRuntime(
        const std::shared_ptr<class MediaPreparedRtpSourceSession>& source);
    ::media::Result<MediaPreparedRawRtpReplayDatagram> receive(int timeoutMs);
    ::media::Status captureStatus();
    ::media::Result<MediaRtpIngressObservation> ingressObservation();
    ::media::Result<MediaPreparedRtpIngressSnapshot> ingressSnapshot(
        const std::shared_ptr<const MediaRawRtpPreparedInputBuffer>& owner,
        const std::optional<MediaRtpIngressSnapshotWait>& wait);
    ::media::Result<std::size_t> preparedByteCapacity() const;
    ::media::Result<MediaPreparedRtpStorageReservation> preparationStorage() const;
    ::media::Result<std::uint64_t> sealedReplayAccessUnitBound() const;
    ::media::Result<std::size_t> maximumDatagramBytes() const;
    ::media::Status configureRuntimeIngress(
        const MediaRtpIngressPlan& plan);
    ::media::Status validateRuntimeIngressPlan(
        const MediaRtpIngressPlan& plan) const;
    bool preparedReplayDrained() const noexcept;
    void notifyRtpDrain() noexcept override;
    ::media::Result<std::optional<std::int64_t>> captureExclusiveBeforeNs(
        std::optional<MediaRtpUdpChannel> channel) const;
    ::media::Status discardReplayMedia();
    ::media::Status retainSuccessorDatagram(std::uint64_t closingGeneration,
        const MediaRtpIngressBatchEntry& entry, const MediaPreparedRawRtpReplayDatagram* replay);
    struct CandidateSequence {
        std::uint64_t firstOrdinal;
        std::int64_t firstObservedNs;
        std::uint16_t lastSequence;
    };
    using CandidateIndex = std::pmr::map<std::uint32_t, CandidateSequence>;
    ::media::Result<std::optional<std::int64_t>> observeCandidateSequence(
        std::uint64_t generation, std::uint32_t ssrc, std::uint16_t sequence, std::int64_t observedNs,
        const MediaPreparedRtpDatagramOwner* replay);
    struct CandidateExpiry {
        std::size_t discarded;
        std::optional<std::int64_t> oldestRemainingNs;
    };
    ::media::Result<CandidateExpiry> expireCandidates(std::uint64_t key, std::int64_t throughNs);
    ::media::Result<std::size_t> discardSuccessorDatagrams(std::uint64_t generation,
        std::uint32_t retiring, std::optional<std::uint32_t> selected);
    ::media::Status releaseSuccessorDatagrams(std::uint64_t retiredGeneration);
    ::media::Result<MediaRtpIngressBatch> receiveRuntimeBatch(
        int timeoutMilliseconds, std::optional<std::int64_t> closingCutoffNs, bool reorderPending);
    ::media::Status finishPreflightCapture();
    ::media::Status interruptReceive() noexcept;
    ::media::Status stop() noexcept;
    void abort() noexcept;

private:
    friend class MediaRtpSourcePreflight;
    ::media::Result<MediaPreparedRtpDatagramOwner> copyRuntimeEntryLocked(const MediaRtpIngressBatchEntry& entry);
    struct CaptureTermination final {
        enum class Reason { CapacityExhausted };
        Reason reason;
        std::size_t wireCapacityBytes;
        std::size_t observedWireBytes;
        std::size_t maximumDatagramBytes;
    };
    ::media::Status continuousPreparationStatusLocked(
        const std::shared_ptr<class MediaPreparedRtpSourceSession>& expected) const;
    ::media::Result<std::uint64_t> accessUnitBoundLocked() const;
    static void runPreflightWorker(void* owner, std::stop_token token, std::size_t index) noexcept;
    static void runRuntimeWorker(void* owner, std::stop_token token, std::size_t index) noexcept;
    void capture(std::stop_token stopToken) noexcept;
    ::media::Status installRuntimeIngressLocked(const MediaRtpIngressPlan& plan);
    ::media::Status startContinuousChannelsLocked(std::size_t currentChannel);
    ::media::Status deliverContinuousDatagram(
        const std::shared_ptr<class MediaPreparedRtpSourceSession>& source, MediaStreamKind stream,
        MediaRtpUdpChannel channel, std::span<const std::uint8_t> bytes,
        std::int64_t observedAtNs, std::stop_token stopToken);
    ::media::Status captureRuntimeBatch(std::stop_token stopToken, std::size_t channelIndex);
    void captureRuntime(std::stop_token stopToken, std::size_t channelIndex) noexcept;

    // Declared before jthreads: their startup objects and stop states die before
    // this ordinary-heap backing reservation is returned.
    MediaPreparationBackingOwner m_workerBacking;
    std::optional<MediaPreparedRawRtpInput> m_prepared;
    std::size_t m_bufferedBytes = 0;
    std::optional<::media::ErrorInfo> m_captureError;
    std::optional<CaptureTermination> m_captureTermination;
    mutable std::mutex m_mutex;
    std::condition_variable m_ready;
    std::jthread m_captureThread;
    std::jthread m_secondaryCaptureThread;
    std::mutex m_deliveryMutex;
    std::array<std::optional<MediaRtpIngressBatch>, 2> m_readyBatches;
    // The fixed ring holds a readable prefix and a suffix reserved for the
    // next generation. Only the latter is hidden from current drain progress.
    struct RetainedSuffix {
        std::uint64_t closingGeneration;
        std::size_t count;
        std::optional<CandidateIndex> candidates;
    };
    std::optional<RetainedSuffix> m_retainedSuffix;
    std::size_t replaySizeLocked() const noexcept;
    bool m_replayingSuccessor = false;
    bool m_drainNotification = false;
    std::int64_t captureExclusiveBeforeNsLocked() const noexcept;
    std::int64_t channelBoundaryNsLocked(std::size_t index) const noexcept;
    std::optional<MediaRawRtpPreparedReplayEpoch> m_replayEpoch;
    std::optional<MediaRtpIngressReceiver> m_runtimeIngress;
    std::optional<MediaRtpIngressReceiver> m_rtcpIngress;
    std::optional<MediaRtpIngressPlan> m_runtimeIngressPlan;
    std::shared_ptr<class MediaPreparedRtpSourceSession> m_continuousSource;
    std::optional<MediaRtpIngressPlan> m_continuousIngressPlan;
    bool m_replayActive = false;
    bool m_preparedQueueConsumed = false;
    bool m_stopped = false;
    bool m_captureStarted = false;
    bool m_captureFinished = false;
};

} // namespace media::ffmpeg::graph
