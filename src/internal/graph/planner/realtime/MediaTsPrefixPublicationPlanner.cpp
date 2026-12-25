#include "internal/graph/planner/realtime/MediaTsPrefixPublicationPlanner.h"

#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"

#include <algorithm>
#include <limits>

namespace media::ffmpeg::graph {

namespace {
// Count releases in [first, horizon). A release at the horizon does not
// precede an AU completing there. The division is independent of AU length.
std::uint64_t releasesBefore(MediaRunningTime horizon, const MediaTsMaintenanceServiceObligation& obligation)
{
    if (horizon <= obligation.release) return 0;
    return 1 + static_cast<std::uint64_t>(horizon.nanoseconds() - obligation.release.nanoseconds() - 1) /
        static_cast<std::uint64_t>(obligation.repeatInterval.nanoseconds());
}

::media::Result<std::uint64_t> periodicTailRate(const MediaTsUnpublishedTail& tail, MediaRunningTime start,
    std::span<const MediaTsMaintenanceServiceObligation> maintenance, const MediaTsPrefixServicePlan& service)
{
    using Result = ::media::Result<std::uint64_t>;
    const auto zero = MediaRunningTime::fromNanoseconds(0);
    const auto rateAt = [&](MediaRunningTime horizon) -> Result {
        auto span = horizon.checkedSubtract(start);
        if (!span) return Result::failure(span.error());
        std::uint64_t occupied = 0;
        std::size_t prefixes = 0;
        for (const auto& obligation : maintenance) {
            const auto count = releasesBefore(horizon, obligation);
            if (!count) continue;
            const auto cost = static_cast<std::uint64_t>(obligation.pacedTransportDuration.nanoseconds());
            // Once maintenance fills this horizon its peak-rate result is
            // determined. Avoid multiplying a huge period count needlessly.
            if (span.value() <= zero || count > (static_cast<std::uint64_t>(span.value().nanoseconds()) - occupied) / cost)
                return service.pacingRateForTail(tail.payloadBytes, tail.datagramCount, zero, zero, 0);
            occupied += count * cost;
            if (count > ((std::numeric_limits<std::size_t>::max)() - prefixes) / obligation.possibleReports)
                return Result::failure(::media::ErrorInfo::invalidArgument("TS maintenance prefix count overflows"));
            prefixes += static_cast<std::size_t>(count) * obligation.possibleReports;
        }
        return service.pacingRateForTail(tail.payloadBytes, tail.datagramCount, span.value(),
            MediaRunningTime::fromNanoseconds(static_cast<std::int64_t>(occupied)), prefixes);
    };
    // Evaluate the deadline and the first/last release boundary of each clock.
    // At each candidate all preceding periods of both clocks are charged.
    // Other boundaries can only improve the floor; they are not needed for
    // safety, and iterating every missed period would make CPU time unbounded.
    // Drain this AU within its planned share of service. The transport
    // deadline still governs admission and expiry, even after the target.
    const auto target = (std::min)(tail.pacingTarget, tail.deadline);
    auto best = rateAt(target);
    if (!best) return best;
    for (const auto& obligation : maintenance) {
        const auto count = releasesBefore(target, obligation);
        if (!count) continue;
        // The count proves this product and sum are strictly below the deadline.
        const auto last = MediaRunningTime::fromNanoseconds(obligation.release.nanoseconds() +
            static_cast<std::int64_t>(count - 1) * obligation.repeatInterval.nanoseconds());
        for (const auto boundary : {obligation.release, last}) {
            if (boundary <= start) continue;
            auto candidate = rateAt(boundary);
            if (!candidate) return candidate;
            if (candidate.value() < best.value()) best = candidate;
        }
    }
    return best;
}
} // namespace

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
                obligation.repeatInterval.nanoseconds() <= 0 || obligation.pacedTransportDuration.nanoseconds() <= 0 ||
                !obligation.possibleReports ||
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
    // Recheck only a complete video PES, after any wait for earlier media or
    // maintenance. Published work is a projection, not proof of a missed
    // window. Even with an empty link the actual remaining time must cover
    // the media itself at peak rate. Equality is still admissible.
    if (tail.startsVideoPes) {
        auto remaining = tail.deadline.checkedSubtract((std::max)(observedNow, tail.release));
        if (!remaining) return Result::failure(remaining.error());
        auto minimum = service.minimumMediaDuration(tail.payloadBytes);
        if (!minimum) return Result::failure(minimum.error());
        if (minimum.value() > remaining.value())
            return Result::success(MediaTsInsufficientVideoWindow{});
    }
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
    // A published prefix is indivisible until its sender receipt arrives.
    // Stop growing it at the next PCR/PSI release, keeping the hard limit
    // for the in-flight datagram and the original maintenance deadlines.
    const auto horizon = maintenance.empty() ? window.completionLimit :
        (std::min)(window.completionLimit, maintenance.front().release);
    auto budget = horizon.checkedSubtract(start);
    if (!budget) return Result::failure(budget.error());
    // The sender only sees this prefix. The remainder shares the original AU
    // deadline, even when maintenance constrains the current prefix.
    auto rate = periodicTailRate(tail, start, maintenance, service);
    if (!rate) return Result::failure(rate.error());
    const auto floor = rate.value();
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
