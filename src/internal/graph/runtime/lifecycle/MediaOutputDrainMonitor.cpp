#include "internal/graph/runtime/lifecycle/MediaOutputDrainMonitor.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/nodes/sync/MediaAvOutputSchedulerNode.h"
#include "internal/graph/runtime/MediaGraphRuntime.h"
#include "internal/graph/sync/MediaAvAggregateCoordination.h"

#include <algorithm>
#include <thread>

namespace media::ffmpeg::graph {
::media::Status waitForOutputDrain(MediaGraphRuntime& runtime,
    const MediaRuntimeBranchDrainPlan& plan, std::chrono::milliseconds pollInterval,
    std::span<const MediaNodeId> members, MediaOutputDrainOwner owner)
{
    const auto* continuous = std::get_if<std::reference_wrapper<const MediaAvOutputDomainRuntimeState>>(&owner);
    const auto* scheduled = std::get_if<std::reference_wrapper<const MediaAvOutputSchedulerNode>>(&owner);
    const auto member = [&](MediaNodeId node) {
        return std::find(members.begin(), members.end(), node) != members.end();
    };
    const auto trace = [&](const char* stage) {
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeLifecycle,
            std::string(continuous ? "continuous_output_drain" : "scheduled_output_drain") + " stage=" + stage);
    };
    trace("requested");
    std::optional<std::uint64_t> lastProgress;
    auto lastProgressAt = std::chrono::steady_clock::now();
    for (;;) {
        if (const auto failure = runtime.threadedExecutor().primaryFailure())
            return ::media::Status::failure(failure->error);
        if (scheduled && scheduled->get().drainRetiredByPurge()) {
            trace("retired_by_purge");
            return ::media::Status::success();
        }
        // The aggregates can keep servicing control traffic after closing
        // their media outputs. Ordinary workers must finish and exit.
        const auto* output = continuous ? &continuous->get() : nullptr;
        const auto drain = output ? output->coordination->drainSnapshot() : MediaAvAggregateDrainSnapshot{};
        const bool sealed = output && output->coordination->snapshot().allInputsSealed;
        std::uint64_t progress = static_cast<std::uint64_t>(drain.videoClosed) +
            static_cast<std::uint64_t>(drain.audioClosed);
        bool complete = true;
        for (const auto id : members) {
            auto state = runtime.threadedExecutor().nodeCompletion(id);
            if (!state) return ::media::Status::failure(state.error());
            const bool finished = state.value().finished && state.value().exited;
            progress += static_cast<std::uint64_t>(finished);
            if (output && id == output->registration.activationOwner)
                complete &= drain.videoClosed || (sealed && finished);
            else if (output && id == output->registration.audioAggregate)
                complete &= drain.audioClosed || (sealed && finished);
            else complete &= finished;
            if (state.value().exited && !state.value().finished)
                return ::media::Status::failure(::media::ErrorInfo::internalError(
                    "Output worker exited before normal drain completion"));
        }
        // Only output-domain media movement counts. Source ingress and purge
        // activity must not keep a blocked output drain alive.
        for (const auto* channel : runtime.context().channels().channels()) {
            if (!member(channel->binding().from.nodeId) ||
                !carriesDrainMedia(channel->binding().payloadKind)) continue;
            progress += channel->metrics().pushed.load(std::memory_order_relaxed);
            progress += channel->metrics().popped.load(std::memory_order_relaxed);
        }
        if (complete) {
            if (const auto failure = runtime.threadedExecutor().primaryFailure())
                return ::media::Status::failure(failure->error);
            trace("completed");
            return ::media::Status::success();
        }
        const auto now = std::chrono::steady_clock::now();
        if (!lastProgress || progress != *lastProgress) { lastProgress = progress; lastProgressAt = now; }
        else if (now - lastProgressAt >= std::chrono::nanoseconds(plan.maximumProgressSilence.nanoseconds()))
            return ::media::Status::failure(::media::ErrorInfo::internalError(
                "Output drain made no media progress within its planned silence bound"));
        std::this_thread::sleep_for(pollInterval);
    }
}
} // namespace media::ffmpeg::graph
