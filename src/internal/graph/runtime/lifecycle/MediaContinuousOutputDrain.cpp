#include "internal/graph/runtime/lifecycle/MediaContinuousOutputDrain.h"
#include "internal/graph/runtime/MediaGraphRuntime.h"
#include "internal/graph/sync/MediaAvAggregateCoordination.h"
#include "internal/graph/runtime/lifecycle/MediaOutputDrainMonitor.h"

#include <algorithm>

namespace media::ffmpeg::graph {
::media::Status MediaContinuousOutputDrain::finish(MediaGraphRuntime& runtime,
    const MediaRuntimeBranchDrainPlan& plan, std::chrono::milliseconds pollInterval)
{
    if (!runtime.threadedRunning() || plan.maximumProgressSilence.nanoseconds() <= 0 || pollInterval.count() <= 0)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Continuous output drain requires running workers and planned positive wait bounds"));
    const MediaAvOutputDomainRuntimeState* output = nullptr;
    for (const auto& domain : runtime.m_avDomains) {
        if (const auto* candidate = std::get_if<MediaAvOutputDomainRuntimeState>(&domain.role)) {
            if (output) return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Continuous output drain requires one registered output domain"));
            output = candidate;
        }
    }
    if (!output || !output->coordination || output->registration.processingMembers.empty())
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "Continuous output drain lacks its registered coordination and members"));
    const auto& registration = output->registration;
    const auto& members = registration.processingMembers;
    const auto member = [&](MediaNodeId node) {
        return std::find(members.begin(), members.end(), node) != members.end();
    };
    if (!member(registration.activationOwner) || !member(registration.audioAggregate))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Continuous output drain registration omits a producer"));
    if (auto status = output->coordination->requestDrain(); !status) return status;
    return waitForOutputDrain(runtime, plan, pollInterval, members, std::cref(*output));
}
} // namespace media::ffmpeg::graph
