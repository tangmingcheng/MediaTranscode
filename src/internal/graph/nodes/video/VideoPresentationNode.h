#pragma once

#include "internal/graph/nodes/FFmpegNodeRuntime.h"
#include <atomic>

namespace media::ffmpeg::graph {

class VideoPresentationTarget {
public:
    virtual ~VideoPresentationTarget() = default;
    virtual Status submit(const MediaBufferRef& buffer, bool refresh) = 0;
    virtual bool submitted() const noexcept = 0;
    virtual bool waiting() const noexcept = 0;
    virtual Status clear() = 0;
};

class VideoPresentationNode final : public FFmpegNodeRuntime {
public:
    VideoPresentationNode(MediaNodeId id, std::unique_ptr<VideoPresentationTarget> target);
    Status start(MediaGraphExecutionContext& context) override;
    Status stop(MediaGraphExecutionContext& context) override;
    void abort(MediaGraphExecutionContext& context) noexcept override;
    std::uint64_t presented() const noexcept { return m_presented.load(); }

    std::uint64_t skipped() const noexcept { return m_skipped.load(); }
    std::uint64_t skippedWaiting() const noexcept { return m_skippedWaiting.load(); }
    void requestRefresh() noexcept { m_refresh.store(true); }
    bool waiting() const noexcept { return m_waiting.load(); }

protected:
    Result<MediaNodeProcessResult> onProcess(MediaGraphExecutionContext& context) override;

private:
    std::unique_ptr<VideoPresentationTarget> m_target;
    std::atomic<std::uint64_t> m_presented{0};
    std::atomic<std::uint64_t> m_skipped{0};
    std::atomic<std::uint64_t> m_skippedWaiting{0};
    std::atomic<bool> m_refresh{false};
    std::atomic<bool> m_waiting{false};
    bool m_formatPending = false;
};
} // namespace media::ffmpeg::graph
