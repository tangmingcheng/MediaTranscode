#pragma once

#include "internal/graph/planner/realtime/MediaDatagramShapingPlan.h"
#include "internal/graph/planner/realtime/MediaTsDatagramEmissionPlan.h"

#include <span>

namespace media::ffmpeg::graph {

struct MediaProjectMpegTsRuntimeOutputPlan;
struct MediaDatagramRemoteEndpointFact;

struct MediaTsPrefixReportFacts final {
    std::uint64_t endpointId;
    std::size_t cnameBytes;
    MediaRunningTime minimumReportInterval;
};

struct MediaTsReleaseRangeService final {
    std::size_t payloadBytes;
    std::size_t datagrams;
    MediaRunningTime mediaDuration;
    MediaRunningTime reportAllowance;
    MediaRunningTime totalDuration;
};

// Hard feasibility uses peak serialization; outstanding work uses pacing demand. A known batch reserves one possible SR;
// unprepared ranges use canonical release coverage and the RTCP interval.
// Both are conservative admission, not a claim that the SR is always due.
class MediaTsPrefixServicePlan final {
public:
    static ::media::Result<MediaTsPrefixServicePlan> create(
        const MediaProjectMpegTsRuntimeOutputPlan& output, const MediaDatagramShapingPlan& shaping,
        std::span<const MediaDatagramRemoteEndpointFact> endpoints);
    // Earliest possible serialization of this PES, before control traffic, discontinuity or queue debt.
    ::media::Result<MediaTsReleaseRangeService> minimumServiceForPes(
        std::size_t framedBytes, bool carriesDts, bool randomAccess) const;
    ::media::Result<MediaRunningTime> minimumMediaDuration(std::size_t payloadBytes) const
    {
        return mediaDurationAtRate(payloadBytes, m_peakRate);
    }
    ::media::Result<MediaRunningTime> durationForPayload(std::size_t payloadBytes,
        std::size_t materializationBatches) const;
    ::media::Result<MediaTsReleaseRangeService> durationForPlannedPrefix(
        std::size_t payloadBytes, std::uint64_t minimumPacingRate) const;
    ::media::Result<MediaTsReleaseRangeService> durationForReleaseRange(std::size_t payloadBytes,
        std::size_t possiblePrefixes, MediaRunningTime firstRelease, MediaRunningTime lastRelease) const;
    ::media::Result<MediaRunningTime> durationForSerialized(std::uint64_t endpointId,
        std::uint64_t regularBytes, std::uint64_t lastBytes, std::size_t datagrams) const;
    ::media::Result<std::uint64_t> pacingRateForTail(std::size_t payloadBytes,
        std::size_t datagrams, MediaRunningTime elapsed, MediaRunningTime occupied,
        std::size_t maintenancePrefixes) const;
    std::size_t materializationBatches(std::size_t datagrams) const noexcept;
    std::size_t maximumPayloadBytes() const noexcept { return m_maximumPayload; }
    std::size_t maximumBatchDatagrams() const noexcept { return m_maximumBatchDatagrams; }

private:
    ::media::Result<MediaRunningTime> mediaDurationAtRate(std::size_t payloadBytes, std::uint64_t rate) const;
    static ::media::Result<MediaTsPrefixServicePlan> create(
        const MediaTsDatagramEmissionPlan& emission,
        const MediaDatagramShapingPlan& shaping,
        std::uint64_t mediaEndpointId,
        std::optional<MediaTsPrefixReportFacts> report);

    std::size_t possibleReports(std::size_t prefixes, MediaRunningTime span) const noexcept;
    ::media::Result<MediaTsReleaseRangeService> durationWithReports(std::size_t payloadBytes, std::size_t reports,
        std::uint64_t mediaRate) const;
    struct Endpoint final {
        std::uint64_t id;
        std::uint64_t networkOverhead;
        std::uint64_t maximumPayload;
    };
    MediaTsPrefixServicePlan(std::uint64_t peakRate, std::uint64_t pacingRate, std::size_t maximumPayload,
        std::size_t packetBytes, std::uint64_t overhead, MediaRunningTime reportDuration,
        Endpoint media, std::optional<Endpoint> control, std::size_t maximumBatchDatagrams,
        MediaRunningTime releaseJitter, std::optional<MediaRunningTime> minimumReportInterval)
        : m_peakRate(peakRate), m_pacingRate(pacingRate), m_maximumPayload(maximumPayload), m_packetBytes(packetBytes),
          m_overhead(overhead), m_reportDuration(reportDuration), m_media(media),
          m_control(control), m_maximumBatchDatagrams(maximumBatchDatagrams),
          m_releaseJitter(releaseJitter), m_minimumReportInterval(minimumReportInterval) {}
    std::uint64_t m_peakRate;
    std::uint64_t m_pacingRate;
    std::size_t m_maximumPayload;
    std::size_t m_packetBytes;
    std::uint64_t m_overhead;
    MediaRunningTime m_reportDuration;
    Endpoint m_media;
    std::optional<Endpoint> m_control;
    std::size_t m_maximumBatchDatagrams;
    MediaRunningTime m_releaseJitter;
    std::optional<MediaRunningTime> m_minimumReportInterval;
};

} // namespace media::ffmpeg::graph
