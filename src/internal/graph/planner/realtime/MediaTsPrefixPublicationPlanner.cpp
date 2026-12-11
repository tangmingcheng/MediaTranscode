#include "internal/graph/planner/realtime/MediaTsPrefixPublicationPlanner.h"

#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"

#include <algorithm>
#include <limits>

namespace media::ffmpeg::graph {

::media::Result<MediaTsPrefixPublicationDecision>
MediaTsPrefixPublicationPlanner::plan(
    MediaRunningTime prefixRelease,
    MediaRunningTime accessUnitDeadline,
    std::span<const MediaTsMaintenanceServiceObligation> maintenance,
    MediaRunningTime observedNow,
    const MediaTsPublishedWorkService& publishedWork,
    MediaRunningTime requiredServiceDuration,
    MediaTsPublicationOrder order)
{
    using Result = ::media::Result<MediaTsPrefixPublicationDecision>;
    if (prefixRelease.nanoseconds() < 0 ||
        accessUnitDeadline <= prefixRelease ||
        observedNow.nanoseconds() < 0 ||
        publishedWork.availableAt < observedNow ||
        requiredServiceDuration.nanoseconds() <= 0 ||
        (order != MediaTsPublicationOrder::YieldMediaToDueMaintenance &&
         order != MediaTsPublicationOrder::PreserveSelectedMaintenance))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "MPEG-TS prefix publication requires valid AU and maintenance timing facts"));

    // Backward latest-start calculation for the supplied FIFO obligations.
    // This protects their deadlines under the service model; it does not
    // establish schedulability with unknown debt or OS scheduling delay.
    auto limit = accessUnitDeadline;
    if (!maintenance.empty()) {
        auto nextStart = maintenance.back().completionDeadline;
        for (std::size_t index = maintenance.size(); index != 0; --index) {
            const auto& obligation = maintenance[index - 1];
            if (obligation.release.nanoseconds() < 0 ||
                obligation.completionDeadline <= obligation.release ||
                obligation.serviceDuration.nanoseconds() <= 0 ||
                (index > 1 && maintenance[index - 2].release > obligation.release))
                return Result::failure(::media::ErrorInfo::invalidArgument(
                    "MPEG-TS maintenance requires ordered release, deadline and service facts"));
            auto start = (std::min)(nextStart, obligation.completionDeadline)
                .checkedSubtract(obligation.serviceDuration);
            if (!start) return Result::failure(start.error());
            if (start.value() < obligation.release)
                return Result::failure(::media::ErrorInfo::invalidArgument(
                    "MPEG-TS imminent maintenance exceeds its original deadlines under conservative service admission"));
            nextStart = start.value();
        }
        limit = (std::min)(limit, nextStart);
    }
    auto earliestStart = (std::max)(prefixRelease, publishedWork.availableAt);
    // Accepted work includes conservative possible-report demand, not a
    // reservation of shared-scope capacity. Due checks still use real now.
    auto earliestCompletion = earliestStart.checkedAdd(requiredServiceDuration);
    if (!earliestCompletion) return Result::failure(earliestCompletion.error());
    if (!maintenance.empty() && order == MediaTsPublicationOrder::YieldMediaToDueMaintenance) {
        const auto nextRelease = maintenance.front().release;
        // A late AU must retire before maintenance outside its original window.
        if (nextRelease < accessUnitDeadline && (observedNow >= nextRelease ||
            prefixRelease >= nextRelease || earliestCompletion.value() > limit))
            return Result::success(MediaTsMaintenancePublicationBoundary{nextRelease});
    }
    if (limit <= prefixRelease)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "MPEG-TS publication has no canonical service window before its successor"));

    // This checks conservative serialization demand, not scheduling delays.
    // Sender completion must still be checked against both recorded limits.
    return Result::success(MediaTsPrefixPublicationWindow{
        prefixRelease, accessUnitDeadline, limit, publishedWork.observation});
}

::media::Result<MediaTsPrefixBatchDecision>
MediaTsPrefixPublicationPlanner::planBatch(
    const MediaTsUnpublishedTail& tail,
    MediaTsPrefixPublicationCapacity capacity,
    const MediaTsPrefixServicePlan& service,
    std::span<const MediaTsMaintenanceServiceObligation> maintenance,
    MediaRunningTime observedNow,
    const MediaTsPublishedWorkService& publishedWork)
{
    using Result = ::media::Result<MediaTsPrefixBatchDecision>;
    const auto width = service.maximumPayloadBytes();
    if (!width || !tail.payloadBytes || !tail.datagramCount ||
        (tail.payloadBytes - 1) / width + 1 != tail.datagramCount ||
        !service.maximumBatchDatagrams())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "MPEG-TS prefix batch requires the actual contiguous AU geometry"));

    const auto firstBytes = (std::min)(width, tail.payloadBytes);
    auto firstDuration = service.durationForPayload(firstBytes, 1);
    if (!firstDuration) return Result::failure(firstDuration.error());
    // Preserve the original single-datagram failure/yield before considering
    // batching. In particular, available capacity cannot bypass due maintenance.
    auto first = plan(tail.release, tail.deadline, maintenance, observedNow,
        publishedWork, firstDuration.value(),
        MediaTsPublicationOrder::YieldMediaToDueMaintenance);
    if (!first) return Result::failure(first.error());
    if (const auto* boundary = std::get_if<MediaTsMaintenancePublicationBoundary>(&first.value()))
        return Result::success(*boundary);
    const auto window = std::get<MediaTsPrefixPublicationWindow>(first.value());
    if (!capacity.availableHolders || capacity.availablePayloadBytes < firstBytes)
        return Result::failure(::media::ErrorInfo::wouldBlock(
            "MPEG-TS protocol prefix awaits queue capacity"));

    // The existing network ledger admits a complete shaping batch plus a
    // possible RTP report, including preparation/active/handoff and worst-case
    // wire partitions. Only mux-local free geometry is read here; global and
    // network snapshots are not reservations of transient capacity.
    auto maximum = (std::min)(tail.datagramCount, service.maximumBatchDatagrams());
    if (capacity.availablePayloadBytes < tail.payloadBytes)
        maximum = (std::min)(maximum, static_cast<std::size_t>(capacity.availablePayloadBytes / width));
    // The validated tail geometry proves count*width is representable for
    // every nonfinal prefix. The final prefix uses its actual short payload.
    const auto bytesFor = [&](std::size_t count) {
        return count == tail.datagramCount ? tail.payloadBytes : count * width;
    };
    const auto start = (std::max)(tail.release, publishedWork.availableAt);
    auto budget = window.completionLimit.checkedSubtract(start);
    if (!budget) return Result::failure(budget.error());
    // The sender only sees this prefix. The remainder shares the original AU
    // deadline, even when maintenance constrains the current prefix.
    auto remaining = tail.deadline.checkedSubtract(start);
    if (!remaining) return Result::failure(remaining.error());
    auto occupied = MediaRunningTime::fromNanoseconds(0);
    std::size_t maintenancePrefixes = 0;
    std::optional<std::uint64_t> beforeMaintenanceRate;
    // The AU can finish before any pending maintenance release, or continue
    // after it. Compare those horizons; charge only unpublished intervening TS
    // service. All participants share one RTCP report interval.
    for (const auto& obligation : maintenance) {
        if (obligation.release >= tail.deadline) break;
        if (obligation.release > start) {
            auto span = obligation.release.checkedSubtract(start);
            if (!span) return Result::failure(span.error());
            auto candidate = service.pacingRateForTail(tail.payloadBytes, tail.datagramCount,
                span.value(), occupied, maintenancePrefixes);
            if (!candidate) return Result::failure(candidate.error());
            if (!beforeMaintenanceRate || candidate.value() < *beforeMaintenanceRate)
                beforeMaintenanceRate = candidate.value();
        }
        auto next = occupied.checkedAdd(obligation.pacedTransportDuration);
        if (!next) return Result::failure(next.error());
        occupied = next.value();
        if (obligation.possibleReports > (std::numeric_limits<std::size_t>::max)() - maintenancePrefixes)
            return Result::failure(::media::ErrorInfo::invalidArgument("TS maintenance prefix count overflows"));
        maintenancePrefixes += obligation.possibleReports;
    }
    auto rate = service.pacingRateForTail(tail.payloadBytes, tail.datagramCount, remaining.value(),
        occupied, maintenancePrefixes);
    if (!rate) return Result::failure(rate.error());
    const auto floor = beforeMaintenanceRate ? (std::min)(rate.value(), *beforeMaintenanceRate) : rate.value();
    // Keep the smallest legal prefix when projected service is short. Only
    // the sender resolves actual expiry. Already-expired work can drain in bulk.
    std::size_t selected = observedNow > window.completionLimit ? maximum : 1;
    while (selected < maximum) {
        const auto distance = maximum - selected;
        const auto candidate = selected + distance / 2 + distance % 2;
        // Size the publication at the same pacing floor carried to the sender.
        auto duration = service.durationForPlannedPrefix(bytesFor(candidate), floor);
        if (!duration) return Result::failure(duration.error());
        // A typed duration comparison is infeasibility, not a suppressed error.
        // All candidates share the original release, accepted snapshot and
        // backward latest-start window, so positive per-datagram demand is monotone.
        if (duration.value().totalDuration <= budget.value()) selected = candidate;
        else maximum = candidate - 1;
    }
    return Result::success(MediaTsPrefixBatch{selected, bytesFor(selected), window, floor});
}

} // namespace media::ffmpeg::graph
