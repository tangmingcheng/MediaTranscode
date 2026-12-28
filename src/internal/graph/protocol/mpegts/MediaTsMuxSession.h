#pragma once
#include "internal/graph/diagnostics/MediaAccessUnitProcessingTrace.h"

#include "internal/graph/protocol/mpegts/MediaTsAccessUnitView.h"
#include "internal/graph/protocol/mpegts/MediaTsMaterializedStreamConfig.h"
#include "internal/graph/protocol/mpegts/MediaTsPendingEmission.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/diagnostics/MediaTsEmissionDiagnostics.h"
#include "internal/graph/time/MediaMasterClock.h"
#include "internal/graph/runtime/buffer/MediaMpegTsProtocolDatagramBatchBuffer.h"

#include "internal/graph/runtime/storage/MediaFixedCapacityStorage.h"
#include "internal/graph/runtime/buffer/MediaWireGlobalSequenceState.h"
#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"
#include <memory>
#include <array>
#include <optional>
#include <variant>
#include <utility>
#include <vector>

namespace media::ffmpeg::graph {

class MediaTsMuxSession final {
public:
    struct VideoOnlyStreams final {
        MediaTsMaterializedVideoConfig video;
    };
    struct AudioVideoStreams final {
        MediaTsMaterializedVideoConfig video;
        MediaTsMaterializedAudioConfig audio;
    };
    using MaterializedStreams = std::variant<
        VideoOnlyStreams,
        AudioVideoStreams>;

    struct Binding final {
        MediaTsMuxPlan plan;
        MediaTsDatagramEmissionPlan emission;
        MediaProtocolOutputActivation activation;
        MediaTsProgramClockOrigin programOrigin;
        std::shared_ptr<const MediaMasterClock> masterClock;
        MaterializedStreams streams;
        bool startsWithDiscontinuity;
        std::shared_ptr<MediaWireGlobalSequenceState> transport;
        std::shared_ptr<MediaNodeWakeup> producerWakeup;
        MediaTsPrefixServicePlan prefixService;
    };
    struct AdvanceResult final {
        MediaRunningTime nextDeadline;
        std::size_t packetsWritten;
        // Finishing an AU is progress even when its entire PES is discarded.
        // A retired peer can still be waiting for its sender receipt.
        bool finishedPendingEmission;
    };
    static ::media::Result<std::unique_ptr<MediaTsMuxSession>> create(Binding binding);
    ~MediaTsMuxSession();

    ::media::Status start(MediaRunningTime emitOnMaster);
    ::media::Result<AdvanceResult> poll(MediaRunningTime masterNow);
    ::media::Result<AdvanceResult> advanceThrough(MediaRunningTime emitOnMaster);
    ::media::Result<AdvanceResult> writeAccessUnit(
        const MediaTsAccessUnitView& unit,
        MediaRunningTime actualMasterNow,
        const MediaAccessUnitMuxObservation& observation);
    ::media::Status finish();
    void abort() noexcept;
    bool hasPendingEmission() const noexcept;
    bool canPrepareFollowing() const noexcept;
    ::media::Status prepareFollowing(const MediaTsAccessUnitView& unit,
        const MediaAccessUnitMuxObservation& observation);
    bool hasScheduledBatch() const noexcept;
    ::media::Result<MediaBufferRef> takeScheduledBatch();

private:
    ::media::Result<MediaTsPendingEmission> prepareAccessUnit(
        const MediaTsAccessUnitView& unit, const MediaAccessUnitMuxObservation& observation);
    enum class State : std::uint8_t { Created, Open, Finished, Poisoned };

    MediaTsMuxSession(Binding binding,
                      MediaTsOutputClockGenerator clock,
                      MediaTsTransportPacketizer packetizer,
                      MediaTsProgramTables tables,
                      MediaFixedCapacityStorage<MediaBufferRef> protocolBatches) noexcept;
    ::media::Result<std::size_t> writeDueMaintenance(
        bool psiDue,
        bool pcrDue,
        MediaRunningTime deadline,
        MediaRunningTime availableThrough);
    ::media::Result<std::array<MediaTsMaintenanceServiceObligation, 2>>
    maintenanceObligations(MediaRunningTime nextPcr, MediaRunningTime nextPsi) const;
    ::media::Result<MediaTsPublishedWorkService> acceptedWorkObservation(MediaRunningTime observedNow);
    ::media::Result<std::size_t> writeCursorThrough(
        MediaTsPacketCursor& cursor,
        MediaRunningTime availableThrough,
        MediaRunningTime completionLimit,
        const MediaTsAcceptedWorkObservation& acceptedWork);
    ::media::Result<AdvanceResult> emitPendingThrough(
        MediaRunningTime masterNow);
    ::media::Result<AdvanceResult> finishPendingEmission(
        MediaTsAccessUnitCompletion completion);
    ::media::Result<std::size_t> preparePendingPrefix(
        const MediaTsPrefixBatch& prefix);
    ::media::Status validateProtocolBatchCapacity(std::uint64_t bytes) const;
    ::media::Result<AdvanceResult> advanceThroughAvailable(
        MediaRunningTime emitOnMaster,
        MediaRunningTime availableThrough);
    ::media::Result<std::size_t> materializeMaintenanceThrough(
        MediaRunningTime deadline,
        MediaRunningTime availableThrough);
    ::media::Status retireEmission(MediaTsPendingEmission& emission,
        const MediaAccessUnitMuxObservation& observation);
    ::media::Status poison(::media::ErrorInfo error);
    ::media::Status stateFailure(const char* action);
    ::media::Result<AdvanceResult> advanceFailure(::media::ErrorInfo error);
    void logEmissionProgress(bool force = false);
    void logEmissionFinal(const char* exitReason);
    void logAccessUnitObservations(bool aborted) noexcept;

    MediaTsMuxPlan m_plan;
    MediaTsDatagramEmissionPlan m_emissionPlan;
    MediaProtocolOutputActivation m_activation;
    std::shared_ptr<const MediaMasterClock> m_masterClock;
    std::shared_ptr<MediaWireGlobalSequenceState> m_transport;
    std::shared_ptr<MediaNodeWakeup> m_producerWakeup;
    MediaTsPrefixServicePlan m_prefixService;
    MaterializedStreams m_streams;
    MediaTsOutputClockGenerator m_clock;
    MediaTsTransportPacketizer m_packetizer;
    MediaTsProgramTables m_tables;
    MediaFixedCapacityStorage<MediaBufferRef> m_protocolBatches;
    std::uint64_t m_protocolBatchBytes = 0;
    std::optional<MediaTsDatagramEmissionSchedule> m_emissionSchedule;
    struct PreparedFollowing {
        MediaTsPendingEmission emission;
        MediaScheduledStream stream;
        std::uint64_t canonicalSequence;
        std::optional<std::int64_t> preparationBegin, preparationEnd;
    };
    struct PreparationObservation {
        bool prefetched;
        std::optional<std::int64_t> begin, end, activated, firstPoll;
    };
    std::optional<PreparationObservation> m_preparationObservation;
    struct RetiringEmission {
        MediaTsPendingEmission emission;
        MediaAccessUnitMuxObservation observation;
    };
    std::optional<RetiringEmission> m_retiring;
    std::optional<PreparedFollowing> m_following;
    std::optional<MediaTsPendingEmission> m_pendingEmission;
    std::optional<MediaAccessUnitMuxObservation> m_pendingObservation;
    using CompletedObservation = std::pair<MediaAccessUnitMuxObservation, MediaTsPrefixCommitObservation>;
    std::array<std::optional<CompletedObservation>, 2> m_previousCompletedByStream{};
    MediaTsEmissionDiagnostics m_emissionDiagnostics;
    bool m_emissionFinalLogged = false;
    MediaGraphDiagnosticSampler m_emissionDiagnosticSampler{
        MediaGraphDiagnosticLevel::Flow};
    State m_state = State::Created;
    std::optional<::media::ErrorInfo> m_failure;
    std::optional<MediaRunningTime> m_lastAdvance;
    std::optional<MediaRunningTime> m_lastAccessUnitEmission;
    MediaRunningTime m_nextPsi;
    MediaRunningTime m_nextPcr;
    std::vector<std::uint8_t> m_videoFramingWorkspace;
    std::vector<std::uint8_t> m_audioFramingWorkspace;
};

} // namespace media::ffmpeg::graph
