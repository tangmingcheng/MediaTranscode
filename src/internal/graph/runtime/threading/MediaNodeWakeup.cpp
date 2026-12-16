#include "internal/graph/runtime/threading/MediaNodeWakeup.h"
#include "internal/graph/diagnostics/MediaNodeWaitObservation.h"

#include <algorithm>
#include <limits>
#include <string>
#include <exception>
#include <system_error>
#include "internal/graph/runtime/threading/MediaLinuxTimerSlackScope.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#elif defined(__linux__)
#include <cerrno>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace media::ffmpeg::graph {
namespace {

#if defined(_WIN32)
::media::ErrorInfo waitFailure(const char* operation, unsigned long code)
{
    return ::media::ErrorInfo::ioFailure(
        std::string("MediaNodeWakeup ") + operation +
        " failed with Windows error " + std::to_string(code));
}
#elif defined(__linux__)
::media::ErrorInfo slackFailure(MediaLinuxTimerSlackScope::Failure failure)
{
    const char* operation = failure.operation == MediaLinuxTimerSlackScope::Operation::Read ? "read"
        : failure.operation == MediaLinuxTimerSlackScope::Operation::Set ? "set" : "restore";
    return ::media::ErrorInfo::ioFailure(
        std::string("MediaNodeWakeup Linux timer slack ") + operation + " failed", failure.code);
}
#endif

} // namespace

MediaNodeWakeup::MediaNodeWakeup() noexcept
{
#if defined(_WIN32)
    m_notificationEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_notificationEvent) {
        m_platformError = GetLastError();
        return;
    }
    m_deadlineTimer = CreateWaitableTimerExW(
        nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
        TIMER_ALL_ACCESS);
    if (!m_deadlineTimer) m_platformError = GetLastError();
#endif
}

MediaNodeWakeup::~MediaNodeWakeup()
{
#if defined(_WIN32)
    if (m_deadlineTimer) CloseHandle(m_deadlineTimer);
    if (m_notificationEvent) CloseHandle(m_notificationEvent);
#endif
}

MediaNodeWakeup::Sequence MediaNodeWakeup::sequence() const noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_sequence;
}

void MediaNodeWakeup::notify() noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    ++m_sequence;
    if (m_activeWaitPolicy ==
        MediaNodeDeadlineWakePolicy::DeadlineOrCancellation) {
        return;
    }
#if defined(_WIN32)
    if (m_platformError == 0 &&
        !SetEvent(static_cast<HANDLE>(m_notificationEvent))) {
        m_platformError = GetLastError();
    }
#else
    m_condition.notify_one();
#endif
}

::media::Result<MediaNodeWakeup::WaitOutcome> MediaNodeWakeup::wait(
    Sequence observedSequence,
    MediaNodeDeadlineWakePolicy wakePolicy,
    std::optional<std::chrono::nanoseconds> timeout,
    MediaNodeWaitObservation* observation)
{
#if defined(__linux__)
    // Sample before platform diagnostics, locking, or timer setup. None of
    // that work may renew the caller's original relative timeout.
    const auto waitEntered = std::chrono::steady_clock::now();
#endif
    MediaNodeWaitObservationScope observed(observation);
#if defined(_WIN32)
    if (observation) {
        // Correlate this calling thread with external scheduling evidence.
        // Frequency failure is diagnostic-only and never replaces wait errors.
        observation->windowsProcessId = GetCurrentProcessId();
        observation->windowsThreadId = GetCurrentThreadId();
        LARGE_INTEGER frequency{};
        if (QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0)
            observation->windowsQpcFrequency = frequency.QuadPart;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_platformError != 0) {
            return ::media::Result<WaitOutcome>::failure(
                waitFailure("initialization", m_platformError));
        }
        if (m_interrupted) {
            return ::media::Result<WaitOutcome>::success(
                WaitOutcome::Interrupted);
        }
        if (wakePolicy == MediaNodeDeadlineWakePolicy::InputOrDeadline &&
            m_sequence != observedSequence) {
            return ::media::Result<WaitOutcome>::success(
                WaitOutcome::Notified);
        }
        m_activeWaitPolicy = wakePolicy;
    }
    if (timeout && timeout->count() <= 0) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_activeWaitPolicy.reset();
        return ::media::Result<WaitOutcome>::success(
            WaitOutcome::Deadline);
    }

    HANDLE handles[2]{static_cast<HANDLE>(m_notificationEvent), nullptr};
    DWORD handleCount = 1;
    if (timeout) {
        const std::int64_t nanoseconds = timeout->count();
        const std::int64_t hundredNanoseconds =
            nanoseconds / 100 + (nanoseconds % 100 == 0 ? 0 : 1);
        LARGE_INTEGER dueTime{};
        dueTime.QuadPart = -(std::max)(std::int64_t{1}, hundredNanoseconds);
        if (observation) {
            observation->windowsDue100ns = dueTime.QuadPart;
            observation->armBefore = mediaSteadyClockNowNs();
        }
        const BOOL armed = SetWaitableTimerEx(
            static_cast<HANDLE>(m_deadlineTimer), &dueTime, 0,
            nullptr, nullptr, nullptr, 0);
        const DWORD armError = armed ? ERROR_SUCCESS : GetLastError();
        if (observation) {
            observation->armAfter = mediaSteadyClockNowNs();
            if (!armed) observation->windowsError = armError;
        }
        if (!armed) {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_activeWaitPolicy.reset();
            return ::media::Result<WaitOutcome>::failure(
                waitFailure("deadline arm", armError));
        }
        handles[1] = static_cast<HANDLE>(m_deadlineTimer);
        handleCount = 2;
    }

    if (observation) observation->apiBefore = mediaSteadyClockNowNs();
    const DWORD waited = WaitForMultipleObjects(
        handleCount, handles, FALSE, INFINITE);
    const DWORD waitError = waited == WAIT_FAILED ? GetLastError() : ERROR_SUCCESS;
    if (observation) {
        observation->apiReturned = mediaSteadyClockNowNs();
        observation->windowsWaitResult = waited;
        if (waited == WAIT_FAILED) observation->windowsError = waitError;
    }
    if (timeout && waited == WAIT_OBJECT_0) {
        (void)CancelWaitableTimer(static_cast<HANDLE>(m_deadlineTimer));
    }
    if (waited == WAIT_FAILED) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_activeWaitPolicy.reset();
        return ::media::Result<WaitOutcome>::failure(
            waitFailure("wait", waitError));
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    m_activeWaitPolicy.reset();
    if (m_platformError != 0) {
        return ::media::Result<WaitOutcome>::failure(
            waitFailure("notification", m_platformError));
    }
    if (m_interrupted) {
        return ::media::Result<WaitOutcome>::success(
            WaitOutcome::Interrupted);
    }
    if (m_sequence != observedSequence || waited == WAIT_OBJECT_0) {
        return ::media::Result<WaitOutcome>::success(
            WaitOutcome::Notified);
    }
    return ::media::Result<WaitOutcome>::success(
        WaitOutcome::Deadline);
#else
    // Read the actual calling worker's platform facts. These observations do
    // not change its scheduling policy or replace a wait failure.
#if defined(__linux__)
    if (observation) {
        const auto tid = syscall(SYS_gettid);
        if (tid > 0) observation->linuxThreadId = tid;
        const int policy = sched_getscheduler(0);
        if (policy >= 0) observation->linuxSchedulerPolicy = policy;
        if (!timeout || timeout->count() <= 0) {
            const long slack = syscall(SYS_prctl, PR_GET_TIMERSLACK, 0UL, 0UL, 0UL, 0UL);
            if (slack >= 0) observation->linuxTimerSlackNs = slack;
            else observation->linuxTimerSlackError = errno;
        }
    }
    if (timeout) {
        using Result = ::media::Result<WaitOutcome>;
        using Clock = std::chrono::steady_clock;
        if (waitEntered.time_since_epoch() < Clock::duration::zero() ||
            (*timeout > std::chrono::nanoseconds::zero() && *timeout > Clock::time_point::max() - waitEntered))
            return Result::failure(::media::ErrorInfo::invalidArgument("MediaNodeWakeup Linux deadline is not representable"));
        const auto deadline = *timeout > std::chrono::nanoseconds::zero() ? waitEntered + *timeout : waitEntered;
        std::unique_lock<std::mutex> lock(m_mutex);
        const auto changedPredicate = [&] {
            return m_interrupted || (wakePolicy == MediaNodeDeadlineWakePolicy::InputOrDeadline &&
                m_sequence != observedSequence);
        };
        if (m_interrupted) return Result::success(WaitOutcome::Interrupted);
        if (changedPredicate()) return Result::success(WaitOutcome::Notified);
        if (*timeout <= std::chrono::nanoseconds::zero()) return Result::success(WaitOutcome::Deadline);
        m_activeWaitPolicy = wakePolicy;
        struct PolicyReset final {
            std::optional<MediaNodeDeadlineWakePolicy>& policy;
            ~PolicyReset() { policy.reset(); }
        } policyReset{m_activeWaitPolicy};
        MediaLinuxTimerSlackScope slack(observation);
        if (const auto failed = slack.enter()) return Result::failure(slackFailure(*failed));
        bool changed = false;
        std::exception_ptr waitException;
        if (Clock::now() < deadline) {
            if (observation) observation->apiBefore = mediaSteadyClockNowNs();
            try {
                changed = m_condition.wait_until(lock, deadline, changedPredicate);
            } catch (...) {
                waitException = std::current_exception();
            }
            if (observation) observation->apiReturned = mediaSteadyClockNowNs();
        }
        const auto restoreFailure = slack.restore();
        if (waitException) {
            auto error = [&]() -> ::media::ErrorInfo {
                try { std::rethrow_exception(waitException); }
                catch (const std::system_error& failure) {
                    return ::media::ErrorInfo::ioFailure(
                        std::string("MediaNodeWakeup Linux wait failed: ") + failure.what(), failure.code().value());
                } catch (const std::bad_alloc&) {
                    return ::media::ErrorInfo::allocationFailed("MediaNodeWakeup Linux wait allocation failed");
                } catch (const std::exception& failure) {
                    return ::media::ErrorInfo::internalError(
                        std::string("MediaNodeWakeup Linux wait failed: ") + failure.what());
                } catch (...) {
                    return ::media::ErrorInfo::internalError("MediaNodeWakeup Linux wait threw an unknown exception");
                }
            }();
            if (restoreFailure) error.message += "; secondary: " + slackFailure(*restoreFailure).describe();
            return Result::failure(std::move(error));
        }
        if (restoreFailure) return Result::failure(slackFailure(*restoreFailure));
        if (m_interrupted) return Result::success(WaitOutcome::Interrupted);
        return Result::success(changed ? WaitOutcome::Notified : WaitOutcome::Deadline);
    }
#endif
    std::unique_lock<std::mutex> lock(m_mutex);
    const auto changedPredicate = [&] {
        return m_interrupted ||
            (wakePolicy == MediaNodeDeadlineWakePolicy::InputOrDeadline &&
             m_sequence != observedSequence);
    };
    m_activeWaitPolicy = wakePolicy;
    bool changed = true;
    if (observation) observation->apiBefore = mediaSteadyClockNowNs();
    if (timeout) {
        changed = m_condition.wait_for(lock, *timeout, changedPredicate);
    } else {
        m_condition.wait(lock, changedPredicate);
    }
    if (observation) observation->apiReturned = mediaSteadyClockNowNs();
    m_activeWaitPolicy.reset();
    if (m_interrupted) {
        return ::media::Result<WaitOutcome>::success(
            WaitOutcome::Interrupted);
    }
    return ::media::Result<WaitOutcome>::success(
        changed ? WaitOutcome::Notified : WaitOutcome::Deadline);
#endif
}

::media::Result<MediaNodeWakeup::WaitOutcome> MediaNodeWakeup::waitActive(
    Sequence observedSequence, std::chrono::nanoseconds timeout,
    MediaNodeWaitObservation* observation)
{
    using Result = ::media::Result<WaitOutcome>;
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    MediaNodeWaitObservationScope observed(observation);
    for (;;) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
#if defined(_WIN32)
            if (m_platformError != 0)
                return Result::failure(waitFailure("notification", m_platformError));
#endif
            if (m_interrupted) return Result::success(WaitOutcome::Interrupted);
            if (m_sequence != observedSequence) return Result::success(WaitOutcome::Notified);
        }
        if (Clock::now() - start >= timeout) return Result::success(WaitOutcome::Deadline);
#if defined(_WIN32)
        YieldProcessor();
#elif defined(__aarch64__)
        __asm__ __volatile__("yield");
#elif defined(__x86_64__) || defined(__i386__)
        __builtin_ia32_pause();
#endif
    }
}

void MediaNodeWakeup::interrupt() noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_interrupted = true;
    ++m_sequence;
#if defined(_WIN32)
    if (m_platformError == 0 &&
        !SetEvent(static_cast<HANDLE>(m_notificationEvent))) {
        m_platformError = GetLastError();
    }
#else
    m_condition.notify_all();
#endif
}

void MediaNodeWakeup::reset() noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_interrupted = false;
#if defined(_WIN32)
    if (m_notificationEvent && !ResetEvent(
            static_cast<HANDLE>(m_notificationEvent))) {
        m_platformError = GetLastError();
    }
    if (m_deadlineTimer) {
        (void)CancelWaitableTimer(static_cast<HANDLE>(m_deadlineTimer));
    }
#endif
}

} // namespace media::ffmpeg::graph
