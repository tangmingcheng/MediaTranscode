#include "internal/graph/planner/realtime/MediaRealtimeBranchDrainPlanner.h"

#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/runtime/factory/MediaAvSyncRuntimeBinding.h"

#include <algorithm>

namespace media::ffmpeg::graph {

::media::Result<MediaRuntimeBranchDrainPlan> MediaRealtimeBranchDrainPlanner::plan(
    MediaRunningTime sessionProgressTimeout)
{
    if (sessionProgressTimeout.nanoseconds() <= 0) {
        return ::media::Result<MediaRuntimeBranchDrainPlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Branch drain requires the explicit session media-progress timeout"));
    }
    return ::media::Result<MediaRuntimeBranchDrainPlan>::success(
        MediaRuntimeBranchDrainPlan{sessionProgressTimeout});
}

::media::Result<MediaScheduledOutputDrainPlan> MediaRealtimeBranchDrainPlanner::planScheduled(
    MediaRunningTime sessionProgressTimeout, const MediaGraph& graph,
    const MediaAvSyncRuntimeBinding& binding)
{
    using Result = ::media::Result<MediaScheduledOutputDrainPlan>;
    auto limits = plan(sessionProgressTimeout);
    if (!limits) return Result::failure(limits.error());
    if (!binding.datagramTransport || binding.domains.size() != 1 ||
        binding.domains.front().groupKey != binding.outputGroupKey)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Scheduled drain requires a single synchronized datagram output domain"));
    const auto* domain = std::get_if<MediaAvSharedSourceOutputDomainBinding>(&binding.domains.front().role);
    if (!domain) return Result::failure(::media::ErrorInfo::invalidArgument(
        "Scheduled drain requires the shared source and output registration"));
    const auto& owned = domain->registration.processing.output;
    const auto scheduler = domain->registration.outputScheduler;
    const auto* owner = graph.findNode(scheduler);
    if (!owner || owner->kind != MediaNodeKind::AvOutputScheduler || owned.empty())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Scheduled drain lacks its registered access-unit scheduler"));

    // Follow only media edges. Setup publishers can remain alive until the
    // source is stopped and must neither block drain nor count as progress.
    MediaScheduledOutputDrainPlan result{limits.value(), scheduler, {}};
    auto& members = result.members;
    members.reserve(owned.size());
    members.push_back(scheduler);
    const auto contains = [&](MediaNodeId id) {
        return std::find(members.begin(), members.end(), id) != members.end();
    };
    std::size_t senders = 0;
    for (std::size_t i = 0; i < members.size(); ++i) {
        const auto id = members[i];
        const auto* node = graph.findNode(id);
        if (!node || std::count(owned.begin(), owned.end(), id) != 1)
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "Scheduled drain member lacks unique output ownership"));
        const bool sender = node->kind == MediaNodeKind::ScheduledDatagramSender;
        if (sender) ++senders;
        bool connected = false;
        for (const auto& edge : graph.edges()) {
            if (edge.from.nodeId != id || drainPayload(edge.payloadKind) == MediaDrainPayload::Other) continue;
            connected = true;
            if (contains(edge.to.nodeId)) continue;
            if (members.size() == owned.size()) return Result::failure(::media::ErrorInfo::invalidArgument(
                "Scheduled drain extends beyond the registered output"));
            members.push_back(edge.to.nodeId);
        }
        if (sender == connected) return Result::failure(::media::ErrorInfo::invalidArgument(
            "Scheduled drain must terminate at the datagram sender"));
    }
    if (senders != 1) return Result::failure(::media::ErrorInfo::invalidArgument(
        "Scheduled drain requires exactly one common sender"));
    for (const auto& edge : graph.edges()) {
        if (edge.to.nodeId != scheduler && contains(edge.to.nodeId) &&
            drainPayload(edge.payloadKind) != MediaDrainPayload::Other && !contains(edge.from.nodeId))
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "An output media path bypasses the scheduled drain boundary"));
    }
    return Result::success(std::move(result));
}

} // namespace media::ffmpeg::graph
