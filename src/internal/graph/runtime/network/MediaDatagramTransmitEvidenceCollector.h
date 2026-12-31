#pragma once

#include "internal/graph/runtime/network/MediaDatagramTransmitPort.h"

#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace media::ffmpeg::graph {

struct MediaDatagramTransmitEvidenceTelemetry final {
    std::uint64_t submitted = 0;
    std::uint64_t timestampTracked = 0;
    std::uint64_t timestampUntracked = 0;
    std::uint64_t observed = 0;
    std::uint64_t late = 0;
    std::uint64_t lost = 0;
    std::uint64_t duplicate = 0;
    std::uint64_t crossGeneration = 0;
    std::uint64_t unmatched = 0;
    std::uint64_t retiredPending = 0;
    std::uint64_t retiredDrained = 0;
    bool sequentialIdsUncertain = false;
    std::uint64_t txTimeMissed = 0;
    std::uint64_t txTimeInvalid = 0;
    MediaDatagramTransmitTimestampSource lastTimestampSource =
        MediaDatagramTransmitTimestampSource::Unknown;
    std::uint64_t lastRawTimestampCounter = 0;
    std::uint64_t lastRawTimestampFrequency = 0;
    bool transmitTimestampCoverageComplete = false;
    bool deliveryEvidenceProven = false;
    bool counterSaturated = false;
};

struct MediaDatagramTransmitEvidenceReservation final {
    std::uint64_t evidenceId;
    std::optional<std::uint32_t> platformCorrelationId;
    bool observationRequested;
};

struct MediaDatagramTransmitEvidenceEndpoint final {
    std::uint64_t endpointId;
    MediaDatagramTransmitPort* port;
    MediaDatagramTransmitPortCapabilities capabilities;
};

class MediaDatagramTransmitEvidenceCollector final {
public:
    static ::media::Result<MediaDatagramTransmitEvidenceCollector> create(
        std::uint64_t generation,
        std::uint64_t maximumTrackedDatagrams,
        std::optional<MediaDatagramTransmitEvidencePlan> plan,
        std::optional<MediaDatagramTransmitKernelSchedulePlan> kernelSchedule,
        std::vector<MediaDatagramTransmitEvidenceEndpoint> endpoints);

    ::media::Status reserveBeforeSubmit(
        std::uint64_t endpointId,
        std::span<const std::uint64_t> evidenceIds,
        std::span<const std::optional<std::uint64_t>> launchTimes,
        MediaRunningTime submittedAt,
        std::vector<MediaDatagramTransmitEvidenceReservation>& reservations)
        noexcept;
    void markSubmittedPrefix(std::uint64_t endpointId,
        std::span<const MediaDatagramTransmitEvidenceReservation> reservations,
        std::uint64_t submittedPrefix) noexcept;
    ::media::Status handleWouldBlock(
        std::uint64_t endpointId,
        std::span<MediaDatagramTransmitEvidenceReservation> reservations) noexcept;
    void cancelPrepared(
        std::span<const MediaDatagramTransmitEvidenceReservation> reservations,
        std::uint64_t firstIndex) noexcept;
    ::media::Status drainAvailable(MediaRunningTime now) noexcept;
    ::media::Status settleGeneration(MediaRunningTime now) noexcept;
    ::media::Status beginNextGeneration() noexcept;

    MediaDatagramTransmitEvidenceTelemetry telemetry() const noexcept;

private:
    enum class EntryState { Prepared, Submitted };

    struct Entry final {
        std::uint64_t endpointId;
        std::uint64_t evidenceId;
        std::uint32_t platformCorrelationId;
        std::optional<std::uint32_t> launchTimeLowBits;
        std::optional<MediaRunningTime> launchCorrelationRetainUntil;
        MediaRunningTime submittedAt;
        EntryState state;
        bool timestampExpected;
        bool timestampObserved;
    };

    struct EndpointState final {
        MediaDatagramTransmitPort* port;
        MediaDatagramTransmitPortCapabilities capabilities;
        // The socket outlives an input generation. One past UINT32_MAX means exhausted.
        std::uint64_t nextCorrelationId = 0;
        std::uint64_t generationFirstId = 0;
        bool sequentialIdsUncertain = false;
        // Evidence IDs are strictly positive. Keep only the native lookup key
        // for a submitted timestamp whose evidence has already been settled.
        static constexpr std::uint64_t retiredEvidenceId = 0;
        std::unordered_map<std::uint32_t, std::uint64_t> byPlatformId;
        std::unordered_map<std::uint32_t, std::uint64_t> byLaunchTimeLowBits;
    };

    MediaDatagramTransmitEvidenceCollector(
        std::uint64_t generation,
        std::uint64_t maximumTrackedDatagrams,
        std::optional<MediaDatagramTransmitEvidencePlan> plan,
        std::optional<MediaDatagramTransmitKernelSchedulePlan> kernelSchedule) noexcept;

    ::media::Status coverageFailure(const char* message) noexcept;
    ::media::Status ingestEvent(
        const MediaDatagramTransmitPlatformEvent& event,
        MediaRunningTime now) noexcept;
    void retireTimestamp(EndpointState& endpoint, Entry& entry) noexcept;
    void eraseEntry(std::uint64_t evidenceId) noexcept;
    void incrementCounter(std::uint64_t& counter) noexcept;

    // Native events identify the opening of the socket, not an input restart.
    std::uint64_t m_socketGeneration;
    std::uint64_t m_maximumTrackedDatagrams;
    std::uint64_t m_retiredTimestampCount = 0;
    bool m_hasErrorQueue = false;
    std::optional<MediaDatagramTransmitEvidencePlan> m_plan;
    std::optional<MediaDatagramTransmitKernelSchedulePlan> m_kernelSchedule;
    std::optional<MediaRunningTime> m_launchCorrelationResidence;
    std::unordered_map<std::uint64_t, EndpointState> m_endpoints;
    std::unordered_map<std::uint64_t, Entry> m_entries;
    std::vector<std::uint32_t> m_outstandingPlatformIdsScratch;
    std::vector<std::uint64_t> m_expiredEvidenceIdsScratch;
    std::optional<std::uint64_t> m_lastEvidenceId;
    std::optional<MediaRunningTime> m_lastNow;
    MediaDatagramTransmitEvidenceTelemetry m_telemetry;
    std::optional<::media::ErrorInfo> m_terminalFailure;
};

} // namespace media::ffmpeg::graph
