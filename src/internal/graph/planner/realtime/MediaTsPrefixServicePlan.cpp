#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"
#include "internal/graph/protocol/rtp/MediaRtcpWireGeometry.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"

#include "internal/graph/planner/realtime/MediaRealtimeProtocolOutputPlan.h"
#include "internal/graph/planner/realtime/MediaDatagramTransportPlan.h"

#include "internal/graph/planner/realtime/MediaTsProtocolSeriesBounds.h"

#include <algorithm>
#include <limits>

namespace media::ffmpeg::graph {
namespace {
::media::Result<MediaRunningTime> datagramDuration(std::uint64_t regular, std::uint64_t last,
    std::size_t count, std::uint64_t overhead, std::uint64_t rate)
{
    using Result = ::media::Result<MediaRunningTime>;
    if (!count || !regular || !last || last > regular)
        return Result::failure(::media::ErrorInfo::invalidArgument("TS service datagram geometry is invalid"));
    const auto duration = [&](std::uint64_t bytes) -> ::media::Result<std::int64_t> {
        auto wire = MediaCheckedArithmetic::add(bytes, overhead, "TS service wire bytes");
        if (!wire) return ::media::Result<std::int64_t>::failure(wire.error());
        return MediaCheckedArithmetic::ceilDurationNanoseconds(wire.value(), rate, "TS service duration");
    };
    auto full = duration(regular);
    auto tail = duration(last);
    if (!full || !tail) return Result::failure(!full ? full.error() : tail.error());
    auto total = MediaCheckedArithmetic::multiply(count - 1, static_cast<std::uint64_t>(full.value()),
        "TS service regular datagrams");
    if (!total) return Result::failure(total.error());
    total = MediaCheckedArithmetic::add(total.value(), static_cast<std::uint64_t>(tail.value()), "TS service tail");
    if (!total) return Result::failure(total.error());
    if (total.value() > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()))
        return Result::failure(::media::ErrorInfo::invalidArgument("TS service duration overflows"));
    return Result::success(MediaRunningTime::fromNanoseconds(static_cast<std::int64_t>(total.value())));
}
}

::media::Result<MediaTsPrefixServicePlan> MediaTsPrefixServicePlan::create(
    const MediaProjectMpegTsRuntimeOutputPlan& output, const MediaDatagramShapingPlan& shaping,
    std::span<const MediaDatagramRemoteEndpointFact> endpoints)
{
    const auto* rtp = std::get_if<MediaMpegTsRtpOutputPlan>(&output.transport);
    auto mediaEndpoint = mediaDatagramEndpointId(endpoints, rtp
        ? MediaDatagramProtocolEndpointRole::MpegTsRtp
        : MediaDatagramProtocolEndpointRole::MpegTsUdp);
    if (!mediaEndpoint) return ::media::Result<MediaTsPrefixServicePlan>::failure(mediaEndpoint.error());
    std::optional<MediaTsPrefixReportFacts> report;
    if (rtp) {
        auto endpoint = mediaDatagramEndpointId(endpoints, MediaDatagramProtocolEndpointRole::MpegTsRtcp);
        if (!endpoint) return ::media::Result<MediaTsPrefixServicePlan>::failure(endpoint.error());
        report.emplace(MediaTsPrefixReportFacts{endpoint.value(), rtp->cname().size(),
            rtp->rtcpReporting().minimumAdmissionInterval()});
    }
    return create(output.emission,
        shaping, mediaEndpoint.value(), report);
}

::media::Result<MediaTsPrefixServicePlan> MediaTsPrefixServicePlan::create(
    const MediaTsDatagramEmissionPlan& emission, const MediaDatagramShapingPlan& shaping,
    std::uint64_t mediaEndpointId, std::optional<MediaTsPrefixReportFacts> report)
{
    using Result = ::media::Result<MediaTsPrefixServicePlan>;
    const auto* endpoint = shaping.endpoint(mediaEndpointId);
    // Budget outstanding protocol work at the normal pacing rate. The sender may
    // accelerate to the physical ceiling, but that capacity is not reserved.
    const auto rate = shaping.serviceCurve().pacingWireBytesPerSecond;
    if (!endpoint || !rate || !emission.maximumPayloadBytes() || !emission.packetSizeBytes() ||
        !shaping.batch().maximumDatagrams ||
        shaping.batch().maximumDatagrams > (std::numeric_limits<std::size_t>::max)())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS prefix service requires activated endpoint and rate facts"));
    if ((emission.perDatagramOverheadBytes() != 0) != report.has_value())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS prefix RTP framing and associated report facts disagree"));
    auto maximumDatagram = MediaCheckedArithmetic::add(emission.maximumPayloadBytes(),
        emission.perDatagramOverheadBytes(), "TS prefix maximum datagram bytes");
    if (!maximumDatagram) return Result::failure(maximumDatagram.error());
    if (maximumDatagram.value() > endpoint->maximumDatagramBytes)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS prefix payload exceeds its activated endpoint datagram bound"));
    auto network = MediaCheckedArithmetic::add(endpoint->mtuEvidence.ipHeaderBytes,
        endpoint->mtuEvidence.transportHeaderBytes, "TS prefix network overhead");
    if (!network) return Result::failure(network.error());
    auto overhead = MediaCheckedArithmetic::add(network.value(),
        emission.perDatagramOverheadBytes(), "TS prefix protocol overhead");
    if (!overhead) return Result::failure(overhead.error());
    auto reportDuration = MediaRunningTime::fromNanoseconds(0);
    std::optional<Endpoint> controlEndpoint;
    if (report) {
        if (report->minimumReportInterval.nanoseconds() <= 0)
            return Result::failure(::media::ErrorInfo::invalidArgument("TS prefix report interval is absent"));
        const auto* control = shaping.endpoint(report->endpointId);
        auto payload = MediaRtcpWireGeometry::compoundPayloadBytes(report->cnameBytes);
        if (!control || !payload)
            return Result::failure(!payload ? payload.error() :
                ::media::ErrorInfo::invalidArgument("TS prefix RTCP endpoint is absent"));
        if (payload.value() > control->maximumDatagramBytes)
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "TS prefix RTCP compound exceeds its endpoint datagram bound"));
        auto headers = MediaCheckedArithmetic::add(control->mtuEvidence.ipHeaderBytes,
            control->mtuEvidence.transportHeaderBytes, "TS prefix RTCP headers");
        if (!headers) return Result::failure(headers.error());
        auto wire = MediaCheckedArithmetic::add(payload.value(), headers.value(), "TS prefix RTCP wire bytes");
        if (!wire) return Result::failure(wire.error());
        auto duration = MediaCheckedArithmetic::ceilDurationNanoseconds(wire.value(), rate,
            "TS prefix associated RTCP allowance");
        if (!duration) return Result::failure(duration.error());
        reportDuration = MediaRunningTime::fromNanoseconds(duration.value());
        controlEndpoint = Endpoint{report->endpointId, headers.value(), control->maximumDatagramBytes};
    }
    return Result::success(MediaTsPrefixServicePlan(shaping.serviceCurve().maximumWireBytesPerSecond, rate,
        emission.maximumPayloadBytes(),
        emission.packetSizeBytes(), overhead.value(), reportDuration,
        Endpoint{mediaEndpointId, network.value(), endpoint->maximumDatagramBytes},
        controlEndpoint, static_cast<std::size_t>(shaping.batch().maximumDatagrams),
        report ? std::optional{report->minimumReportInterval} : std::nullopt));
}

::media::Result<MediaTsReleaseRangeService> MediaTsPrefixServicePlan::minimumServiceForPes(
    std::size_t framedBytes, bool carriesDts, bool randomAccess) const
{
    using Result = ::media::Result<MediaTsReleaseRangeService>;
    auto geometry = MediaTsProtocolSeriesBoundsPlanner::measurePes(
        framedBytes, m_maximumPayload / m_packetBytes, carriesDts, randomAccess, false);
    if (!geometry) return Result::failure(geometry.error());
    if (geometry.value().packets > (std::numeric_limits<std::size_t>::max)() / m_packetBytes)
        return Result::failure(::media::ErrorInfo::invalidArgument("TS PES service size overflows"));
    return durationWithReports(geometry.value().packets * m_packetBytes, 0, m_peakRate);
}

::media::Result<MediaRunningTime> MediaTsPrefixServicePlan::durationForPayload(
    std::size_t payloadBytes, std::size_t batches) const
{
    using Result = ::media::Result<MediaRunningTime>;
    if (!payloadBytes || payloadBytes % m_packetBytes)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS prefix service payload must contain complete transport packets"));
    const auto full = payloadBytes / m_maximumPayload;
    const auto tail = payloadBytes % m_maximumPayload;
    const auto count = full + (tail != 0);
    if (batches < materializationBatches(count) || batches > count)
        return Result::failure(::media::ErrorInfo::invalidArgument("TS service requires explicit materialization batch bounds"));
    auto service = durationWithReports(payloadBytes, batches, m_peakRate);
    if (!service) return Result::failure(service.error());
    return Result::success(service.value().totalDuration);
}

::media::Result<MediaTsReleaseRangeService> MediaTsPrefixServicePlan::durationForPlannedPrefix(
    std::size_t payloadBytes, std::uint64_t minimumPacingRate) const
{
    // One prefix is a single publication at one release. Its leading RTCP
    // report, when present, is still charged at the configured service rate.
    return durationWithReports(payloadBytes, m_minimumReportInterval ? 1 : 0,
        (std::max)(m_pacingRate, minimumPacingRate));
}

::media::Result<MediaTsReleaseRangeService> MediaTsPrefixServicePlan::durationForReleaseRange(
    std::size_t payloadBytes, std::size_t possiblePrefixes,
    MediaRunningTime firstRelease, MediaRunningTime lastRelease) const
{
    using Result = ::media::Result<MediaTsReleaseRangeService>;
    if (!payloadBytes || payloadBytes % m_packetBytes || !possiblePrefixes ||
        possiblePrefixes != (payloadBytes - 1) / m_maximumPayload + 1 ||
        firstRelease.nanoseconds() < 0 || lastRelease < firstRelease)
        return Result::failure(::media::ErrorInfo::invalidArgument("TS report release range is invalid"));
    return durationWithReports(payloadBytes, possibleReports(possiblePrefixes,
        MediaRunningTime::fromNanoseconds(lastRelease.nanoseconds() - firstRelease.nanoseconds())), m_pacingRate);
}

std::size_t MediaTsPrefixServicePlan::possibleReports(std::size_t possiblePrefixes, MediaRunningTime span) const noexcept
{
    if (m_minimumReportInterval) {
        // First transaction may already be due. Later reports are separated by
        // at least the shared runtime interval, independent of capacity splits.
        const auto bound = 1 + static_cast<std::uint64_t>(span.nanoseconds()) / static_cast<std::uint64_t>(m_minimumReportInterval->nanoseconds());
        return static_cast<std::size_t>((std::min)(static_cast<std::uint64_t>(possiblePrefixes), bound));
    }
    return 0;
}

::media::Result<MediaRunningTime> MediaTsPrefixServicePlan::mediaDurationAtRate(
    std::size_t payloadBytes, std::uint64_t rate) const
{
    if (!rate || rate > m_peakRate)
        return ::media::Result<MediaRunningTime>::failure(::media::ErrorInfo::invalidArgument(
            "TS service rate is outside the deployed range"));
    if (!payloadBytes || payloadBytes % m_packetBytes)
        return ::media::Result<MediaRunningTime>::failure(::media::ErrorInfo::invalidArgument(
            "TS media service requires complete transport packets"));
    const auto tail = payloadBytes % m_maximumPayload;
    return datagramDuration(m_maximumPayload, tail ? tail : m_maximumPayload,
        payloadBytes / m_maximumPayload + (tail != 0), m_overhead, rate);
}

::media::Result<MediaTsReleaseRangeService> MediaTsPrefixServicePlan::durationWithReports(
    std::size_t payloadBytes, std::size_t reports, std::uint64_t mediaRate) const
{
    using Result = ::media::Result<MediaTsReleaseRangeService>;
    const auto tail = payloadBytes % m_maximumPayload;
    const auto count = payloadBytes / m_maximumPayload + (tail != 0);
    auto media = mediaDurationAtRate(payloadBytes, mediaRate);
    if (!media) return Result::failure(media.error());
    auto reportService = MediaCheckedArithmetic::multiply(reports, static_cast<std::uint64_t>(m_reportDuration.nanoseconds()),
        "TS future report allowance");
    if (!reportService) return Result::failure(reportService.error());
    auto total = MediaCheckedArithmetic::add(static_cast<std::uint64_t>(media.value().nanoseconds()), reportService.value(),
        "TS prefix media and associated RTCP duration");
    if (!total) return Result::failure(total.error());
    if (total.value() > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()))
        return Result::failure(::media::ErrorInfo::invalidArgument("TS prefix service duration overflows"));
    return Result::success(MediaTsReleaseRangeService{payloadBytes, count, media.value(),
        MediaRunningTime::fromNanoseconds(static_cast<std::int64_t>(reportService.value())),
        MediaRunningTime::fromNanoseconds(static_cast<std::int64_t>(total.value()))});
}

::media::Result<std::uint64_t> MediaTsPrefixServicePlan::pacingRateForTail(
    std::size_t payloadBytes, std::size_t datagrams, MediaRunningTime elapsed, MediaRunningTime occupied,
    std::size_t maintenancePrefixes) const
{
    using Result = ::media::Result<std::uint64_t>;
    if (!payloadBytes || datagrams != (payloadBytes - 1) / m_maximumPayload + 1)
        return Result::failure(::media::ErrorInfo::invalidArgument("TS pacing requires a contiguous tail"));
    const auto zero = MediaRunningTime::fromNanoseconds(0);
    if (occupied < zero || maintenancePrefixes > (std::numeric_limits<std::size_t>::max)() - datagrams)
        return Result::failure(::media::ErrorInfo::invalidArgument("Invalid TS maintenance occupancy"));
    if (elapsed <= occupied) return Result::success(m_peakRate);
    const auto available = MediaRunningTime::fromNanoseconds(elapsed.nanoseconds() - occupied.nanoseconds());

    // Use the same RTCP release-range allowance and per-packet service model
    // as publication admission. Only the remaining interval can carry media.
    auto nominal = durationWithReports(payloadBytes, possibleReports(datagrams + maintenancePrefixes, elapsed), m_pacingRate);
    if (!nominal) return Result::failure(nominal.error());
    if (nominal.value().totalDuration <= available) return Result::success(m_pacingRate);
    auto mediaBudget = available.checkedSubtract(nominal.value().reportAllowance);
    if (!mediaBudget) return Result::failure(mediaBudget.error());
    if (mediaBudget.value() <= zero) return Result::success(m_peakRate);

    // The sum of N individually rounded-up serialization times exceeds the
    // rounded sum by at most N-1 ns. Reserve exactly that bound in the inverse.
    const auto budgetNs = static_cast<std::uint64_t>(mediaBudget.value().nanoseconds());
    if (budgetNs <= datagrams - 1) return Result::success(m_peakRate);
    auto headers = MediaCheckedArithmetic::multiply(datagrams, m_overhead, "TS tail wire headers");
    if (!headers) return Result::failure(headers.error());
    auto bytes = MediaCheckedArithmetic::add(payloadBytes, headers.value(), "TS tail wire bytes");
    if (!bytes) return Result::failure(bytes.error());
    const auto mediaNs = budgetNs - (datagrams - 1);
    auto peakTime = MediaCheckedArithmetic::ceilDurationNanoseconds(bytes.value(), m_peakRate,
        "TS tail peak service");
    if (!peakTime) return Result::failure(peakTime.error());
    if (mediaNs <= static_cast<std::uint64_t>(peakTime.value())) return Result::success(m_peakRate);
    return MediaCheckedArithmetic::ceilScale(bytes.value(), 1'000'000'000, mediaNs,
        "TS tail pacing demand");
}

std::size_t MediaTsPrefixServicePlan::materializationBatches(std::size_t datagrams) const noexcept
{
    return datagrams / m_maximumBatchDatagrams + (datagrams % m_maximumBatchDatagrams != 0);
}

::media::Result<MediaRunningTime> MediaTsPrefixServicePlan::durationForSerialized(
    std::uint64_t endpointId, std::uint64_t regularBytes, std::uint64_t lastBytes,
    std::size_t datagrams) const
{
    const auto* endpoint = endpointId == m_media.id ? &m_media
        : m_control && endpointId == m_control->id ? &*m_control : nullptr;
    if (!endpoint || regularBytes > endpoint->maximumPayload || lastBytes > endpoint->maximumPayload)
        return ::media::Result<MediaRunningTime>::failure(::media::ErrorInfo::invalidArgument(
            "TS serialized service differs from its activated endpoint"));
    return datagramDuration(regularBytes, lastBytes, datagrams, endpoint->networkOverhead, m_pacingRate);
}

} // namespace media::ffmpeg::graph
