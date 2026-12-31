#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace media::ffmpeg::graph {

// One per compiled execution. Publishers never hold this mutex while
// releasing workers, closing graph channels or inspecting drain predicates.
class MediaExecutionCompletionSignal final {
public:
    std::uint64_t sequence() const noexcept
    {
        std::lock_guard lock(m_mutex);
        return m_sequence;
    }

    void notify() noexcept
    {
        {
            std::lock_guard lock(m_mutex);
            ++m_sequence;
        }
        m_changed.notify_all();
    }

    void waitUntil(std::uint64_t observed, std::chrono::steady_clock::time_point deadline)
    {
        std::unique_lock lock(m_mutex);
        m_changed.wait_until(lock, deadline, [&] { return m_sequence != observed; });
    }

private:
    mutable std::mutex m_mutex;
    std::condition_variable m_changed;
    std::uint64_t m_sequence = 0;
};
} // namespace media::ffmpeg::graph
