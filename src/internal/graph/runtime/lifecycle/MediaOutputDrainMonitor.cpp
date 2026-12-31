#include "internal/graph/runtime/lifecycle/MediaOutputDrainMonitor.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/nodes/sync/MediaAvOutputSchedulerNode.h"
#include "internal/graph/planner/realtime/MediaRealtimeBranchDrainPlanner.h"
#include "internal/graph/runtime/MediaGraphRuntime.h"
#include "internal/graph/sync/MediaAvAggregateCoordination.h"

#include <optional>
#include <system_error>

namespace media::ffmpeg::graph {
::media::Status drainScheduledOutput(MediaGraphRuntime& runtime,
    const MediaScheduledOutputDrainPlan& plan, std::chrono::milliseconds pollInterval)
{
    if (!runtime.threadedRunning() || pollInterval.count() <= 0 ||
        plan.limits.maximumProgressSilence.nanoseconds() <= 0 ||
        plan.members.empty() || plan.members.front() != plan.scheduler)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Scheduled drain requires running workers, planned members and explicit wait bounds"));
    auto* scheduler = dynamic_cast<MediaAvOutputSchedulerNode*>(runtime.scheduler().findNode(plan.scheduler));
    if (!scheduler) return ::media::Status::failure(::media::ErrorInfo::notInitialized(
        "Scheduled drain has no registered access-unit scheduler"));
    if (auto status = scheduler->requestDrain(runtime.context()); !status) return status;
    return waitForOutputDrain(runtime, plan.limits, pollInterval, plan.members, std::cref(*scheduler));
}

::media::Status waitForOutputDrain(MediaGraphRuntime& runtime,
    const MediaRuntimeBranchDrainPlan& plan, std::chrono::milliseconds pollInterval,
    std::span<const MediaNodeId> members, MediaOutputDrainOwner owner)
{
    const auto* continuous = std::get_if<std::reference_wrapper<const MediaAvOutputDomainRuntimeState>>(&owner);
    const auto* scheduled = std::get_if<std::reference_wrapper<const MediaAvOutputSchedulerNode>>(&owner);
    const auto silence = std::chrono::nanoseconds(plan.maximumProgressSilence.nanoseconds());
    const auto trace = [&](const char* stage) {
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeLifecycle,
            std::string(continuous ? "continuous_output_drain" : "scheduled_output_drain") + " stage=" + stage);
    };
    trace("requested");
    std::optional<std::uint64_t> lastProgress;
    auto lastProgressAt = std::chrono::steady_clock::now();
    auto& completion = runtime.context().completionWakeup();
    for (;;) {
        // Snapshot before inspecting any predicate. A completion concurrent with
        // the scan must wake this iteration, but never renew the silence budget.
        const auto scanStartedAt = std::chrono::steady_clock::now();
        const auto observed = completion.sequence();
        if (const auto failure = runtime.threadedExecutor().primaryFailure())
            return ::media::Status::failure(failure->error);
        if (scheduled) {
            using State = MediaAvOutputSchedulerNode::DrainState;
            const auto state = scheduled->get().drainState();
            if (state == State::BeforePublication || state == State::SourceRetired) {
                trace(state == State::BeforePublication ? "before_publication" : "source_retired");
                return ::media::Status::success();
            }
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
            // Before its producer exits a datagram edge may carry periodic
            // PCR/PSI or RTCP indefinitely, even when an upstream AU is
            // stuck. After exit its unread suffix is finite.
            for (const auto* channel : runtime.context().channels().channels()) {
                const auto& edge = channel->binding();
                if (edge.from.nodeId != id) continue;
                const auto payload = drainPayload(edge.payloadKind);
                if (payload == MediaDrainPayload::Other ||
                    (payload == MediaDrainPayload::Datagrams && !finished)) continue;
                progress += channel->metrics().pushed.load(std::memory_order_relaxed);
                progress += channel->metrics().popped.load(std::memory_order_relaxed);
            }
        }
        if (complete) {
            if (const auto failure = runtime.threadedExecutor().primaryFailure())
                return ::media::Status::failure(failure->error);
            trace("completed");
            return ::media::Status::success();
        }
        const auto now = std::chrono::steady_clock::now();
        if (!lastProgress || progress != *lastProgress) { lastProgress = progress; lastProgressAt = now; }
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(now - lastProgressAt);
        if (elapsed >= silence) {
            // Media pushes and pops do not signal worker completion. A scan
            // spanning the deadline may have missed progress on an early edge.
            // Require a full scan begun after expiry without renewing the budget.
            if (scanStartedAt - lastProgressAt < silence || completion.sequence() != observed)
                continue;
            return ::media::Status::failure(::media::ErrorInfo::internalError(
                "Output drain made no media progress within its planned silence bound"));
        }
        const auto remaining = silence - elapsed;
        const auto bound = pollInterval <= std::chrono::duration_cast<std::chrono::milliseconds>(remaining)
            ? std::chrono::duration_cast<std::chrono::nanoseconds>(pollInterval) : remaining;
        using Clock = std::chrono::steady_clock;
        const auto delay = std::chrono::ceil<Clock::duration>(bound);
        if (now > Clock::time_point::max() - delay)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Output drain deadline is not representable"));
        try {
            completion.waitUntil(observed, now + delay);
        } catch (const std::system_error& error) {
            return ::media::Status::failure(
                ::media::ErrorInfo::ioFailure("Output drain wait failed", error.code().value()));
        }
    }
}
} // namespace media::ffmpeg::graph
