#pragma once
#include "internal/graph/diagnostics/MediaNodeWaitObservation.h"
#include "internal/graph/runtime/threading/MediaNodeWakeup.h"
#include <limits>
#include <array>
#include <ostream>
#include <string_view>

namespace media::ffmpeg::graph {
struct MediaDatagramWaitAttempt final {
    std::uint64_t sequence;
    std::int64_t targetMasterNs;
    std::int64_t sampledMasterNs;
    std::int64_t sampledSteadyNs;
    std::int64_t timeoutNs;
    MediaNodeWaitObservation wait;
    std::optional<MediaNodeWakeup::WaitOutcome> outcome;
    std::optional<std::int64_t> nextMasterNs;
    std::optional<std::int64_t> nextSteadyNs;
};

struct MediaDatagramWaitMetric final {
    std::uint64_t count = 0;
    std::int64_t total = 0;
    std::int64_t maximum = 0;
    void add(std::int64_t value, bool& incomplete) noexcept
    {
        if (value < 0 || count == (std::numeric_limits<std::uint64_t>::max)() ||
            value > (std::numeric_limits<std::int64_t>::max)() - total) {
            incomplete = true; return;
        }
        ++count; total += value; if (value > maximum) maximum = value;
    }
    void append(std::ostream& out, const char* name, std::string_view prefix) const
    {
        out << ' ' << prefix << name << "_count=" << count << ' ' << prefix << name << "_total_ns=" << total
            << ' ' << prefix << name << "_max_ns=" << maximum;
    }
};

// Fixed per-reservation/per-batch aggregates. The API wall interval includes
// timer/event waiting AND thread rescheduling; it is not pure timer latency.
struct MediaDatagramWaitObservation final {
    std::uint64_t attempts = 0;
    std::uint64_t notified = 0;
    std::uint64_t deadlines = 0;
    std::uint64_t interrupted = 0;
    std::uint64_t unavailable = 0;
    bool incomplete = false;
    MediaDatagramWaitMetric call, beforeCall, arm, api, afterCall, targetLateness, linuxSlackSet, linuxSlackRestore;
    std::optional<MediaDatagramWaitAttempt> worst;
    struct LateReturn {
        std::uint64_t sequence;
        std::int64_t targetMasterNs, nextMasterNs, sampledSteadyNs, requestedNs;
        std::optional<std::int64_t> apiBegin, apiEnd, nextSteadyNs;
        MediaNodeWakeup::WaitOutcome outcome;
    };
    std::optional<LateReturn> latestReturn;

    void observe(const MediaDatagramWaitAttempt& sample) noexcept
    {
        const auto increment = [&](std::uint64_t& count) {
            if (count == (std::numeric_limits<std::uint64_t>::max)()) incomplete = true;
            else ++count;
        };
        increment(attempts);
        if (!sample.outcome) increment(unavailable);
        else switch (*sample.outcome) {
            case MediaNodeWakeup::WaitOutcome::Notified: increment(notified); break;
            case MediaNodeWakeup::WaitOutcome::Deadline: increment(deadlines); break;
            case MediaNodeWakeup::WaitOutcome::Interrupted: increment(interrupted); break;
        }
        const auto interval = [&](MediaDatagramWaitMetric& metric,
            std::optional<std::int64_t> begin, std::optional<std::int64_t> end, bool required) {
            if (!begin || !end) { if (required || begin || end) incomplete = true; return; }
            if (*begin < 0 || *end < *begin) { incomplete = true; return; }
            metric.add(*end - *begin, incomplete);
        };
        std::optional<std::int64_t> previous;
        for (const auto& time : std::array{sample.wait.entered, sample.wait.armBefore,
                 sample.wait.armAfter, sample.wait.linuxSlackSetBefore, sample.wait.linuxSlackSetAfter,
                 sample.wait.apiBefore, sample.wait.apiReturned, sample.wait.linuxSlackRestoreBefore,
                 sample.wait.linuxSlackRestoreAfter, sample.wait.returned}) {
            if (!time) continue;
            if (*time < 0 || (previous && *time < *previous)) incomplete = true;
            previous = time;
        }
        const auto previousMaximum = call.maximum;
        interval(call, sample.wait.entered, sample.wait.returned, true);
        interval(beforeCall, sample.sampledSteadyNs, sample.wait.entered, true);
        interval(arm, sample.wait.armBefore, sample.wait.armAfter, false);
        interval(api, sample.wait.apiBefore, sample.wait.apiReturned, false);
        interval(linuxSlackSet, sample.wait.linuxSlackSetBefore, sample.wait.linuxSlackSetAfter, false);
        interval(linuxSlackRestore, sample.wait.linuxSlackRestoreBefore, sample.wait.linuxSlackRestoreAfter, false);
        interval(afterCall, sample.wait.returned, sample.nextSteadyNs, true);
        if (!sample.outcome || !sample.nextMasterNs || sample.targetMasterNs < 0 ||
            sample.sampledMasterNs < 0 || sample.timeoutNs <= 0 ||
            (sample.nextMasterNs && *sample.nextMasterNs < sample.sampledMasterNs)) incomplete = true;
        else {
            const auto late = *sample.nextMasterNs > sample.targetMasterNs
                ? *sample.nextMasterNs - sample.targetMasterNs : 0;
            const auto previousLatest = targetLateness.maximum;
            targetLateness.add(late, incomplete);
            if (late > previousLatest && targetLateness.maximum == late) {
                latestReturn = LateReturn{sample.sequence, sample.targetMasterNs, *sample.nextMasterNs,
                    sample.sampledSteadyNs, sample.timeoutNs, sample.wait.apiBefore,
                    sample.wait.apiReturned, sample.nextSteadyNs, *sample.outcome};
            }
        }
        if (!worst || call.maximum > previousMaximum) worst = sample;
    }

    static const char* outcomeName(MediaNodeWakeup::WaitOutcome outcome) noexcept
    {
        switch (outcome) {
        case MediaNodeWakeup::WaitOutcome::Notified: return "notified";
        case MediaNodeWakeup::WaitOutcome::Deadline: return "deadline";
        case MediaNodeWakeup::WaitOutcome::Interrupted: return "interrupted";
        }
        return "unavailable";
    }

    void append(std::ostream& out, std::string_view prefix) const
    {
        out << ' ' << prefix << "wait_attempts=" << attempts << ' ' << prefix << "wait_incomplete=" << incomplete
            << ' ' << prefix << "wait_notified_count=" << notified << ' ' << prefix << "wait_deadline_count=" << deadlines
            << ' ' << prefix << "wait_interrupted_count=" << interrupted << ' ' << prefix << "wait_unavailable_count=" << unavailable;
        call.append(out, "wait_call", prefix); beforeCall.append(out, "wait_before_call", prefix);
        arm.append(out, "wait_arm", prefix); api.append(out, "wait_api_wall", prefix);
        linuxSlackSet.append(out, "wait_linux_slack_set", prefix); linuxSlackRestore.append(out, "wait_linux_slack_restore", prefix);
        afterCall.append(out, "wait_return_to_next_clock", prefix); targetLateness.append(out, "wait_target_lateness", prefix);
        if (latestReturn) {
            const auto& attempt = *latestReturn;
            out << ' ' << prefix << "max_lateness_sequence=" << attempt.sequence
                << ' ' << prefix << "max_lateness_target_master_ns=" << attempt.targetMasterNs
                << ' ' << prefix << "max_lateness_next_master_ns=" << attempt.nextMasterNs
                << ' ' << prefix << "max_lateness_requested_ns=" << attempt.requestedNs
                << ' ' << prefix << "max_lateness_outcome=" << outcomeName(attempt.outcome);
            if (attempt.sampledSteadyNs >= 0 && attempt.apiBegin && attempt.apiEnd &&
                attempt.nextSteadyNs && attempt.sampledSteadyNs <= *attempt.apiBegin &&
                *attempt.apiBegin <= *attempt.apiEnd && *attempt.apiEnd <= *attempt.nextSteadyNs) {
                out << ' ' << prefix << "max_lateness_sampled_steady_ns=" << attempt.sampledSteadyNs
                    << ' ' << prefix << "max_lateness_next_steady_ns=" << *attempt.nextSteadyNs;

                out << ' ' << prefix << "max_lateness_api_begin_steady_ns=" << *attempt.apiBegin
                    << ' ' << prefix << "max_lateness_api_end_steady_ns=" << *attempt.apiEnd;
            } else {
                out << ' ' << prefix << "max_lateness_steady_interval=unavailable";
            }
        }
        if (!worst) return;
        const auto& s = *worst;
        const auto field = [&](const char* name, const auto& value) {
            out << ' ' << prefix << name << '=';
            if (value) out << *value; else out << "unavailable";
        };
        out << ' ' << prefix << "worst_wait_metric=call_wall" << ' ' << prefix << "worst_wait_sequence=" << s.sequence
            << ' ' << prefix << "worst_wait_target_master_ns=" << s.targetMasterNs
            << ' ' << prefix << "worst_wait_sampled_master_ns=" << s.sampledMasterNs
            << ' ' << prefix << "worst_wait_sampled_steady_ns=" << s.sampledSteadyNs
            << ' ' << prefix << "worst_wait_timeout_ns=" << s.timeoutNs;
        field("worst_wait_entered_steady_ns", s.wait.entered);
        field("worst_wait_returned_steady_ns", s.wait.returned);
        field("worst_wait_arm_before_steady_ns", s.wait.armBefore);
        field("worst_wait_arm_after_steady_ns", s.wait.armAfter);
        field("worst_wait_api_before_steady_ns", s.wait.apiBefore);
        field("worst_wait_api_returned_steady_ns", s.wait.apiReturned);
        field("worst_wait_windows_due_100ns", s.wait.windowsDue100ns);
        field("worst_wait_windows_result", s.wait.windowsWaitResult);
        field("worst_wait_windows_error", s.wait.windowsError);
        field("worst_wait_windows_pid", s.wait.windowsProcessId);
        field("worst_wait_windows_tid", s.wait.windowsThreadId);
        field("worst_wait_windows_qpc_frequency_hz", s.wait.windowsQpcFrequency);
        field("worst_wait_linux_tid", s.wait.linuxThreadId);
        field("worst_wait_linux_scheduler_policy", s.wait.linuxSchedulerPolicy);
        field("worst_wait_linux_timer_slack_ns", s.wait.linuxTimerSlackNs);
        field("worst_wait_linux_timer_slack_error", s.wait.linuxTimerSlackError);
        field("worst_wait_linux_slack_set_before_ns", s.wait.linuxSlackSetBefore);
        field("worst_wait_linux_slack_set_after_ns", s.wait.linuxSlackSetAfter);
        field("worst_wait_linux_slack_restore_before_ns", s.wait.linuxSlackRestoreBefore);
        field("worst_wait_linux_slack_restore_after_ns", s.wait.linuxSlackRestoreAfter);
        field("worst_wait_linux_slack_set_error", s.wait.linuxSlackSetError);
        field("worst_wait_linux_slack_restore_error", s.wait.linuxSlackRestoreError);
        field("worst_wait_next_master_ns", s.nextMasterNs);
        field("worst_wait_next_steady_ns", s.nextSteadyNs);
        out << ' ' << prefix << "worst_wait_outcome=" << (s.outcome ? outcomeName(*s.outcome) : "unavailable");
    }
};
} // namespace media::ffmpeg::graph
