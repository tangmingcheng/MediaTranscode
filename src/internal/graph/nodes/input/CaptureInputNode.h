#pragma once

#include "internal/graph/nodes/FFmpegNodeRuntime.h"
#include "internal/graph/runtime/capture/MediaCaptureInput.h"

namespace media::ffmpeg::graph {

class CaptureInputNode final : public FFmpegNodeRuntime {
public:
    CaptureInputNode(MediaNodeId id, std::unique_ptr<MediaCaptureInput> session, std::uint32_t buffers, bool copyVideoToGraph, std::optional<int> audioBlock,
                     std::optional<std::uint64_t> initialGeneration);
    ::media::Status start(MediaGraphExecutionContext& context) override;
    ::media::Status stop(MediaGraphExecutionContext& context) override;
    void abort(MediaGraphExecutionContext& context) noexcept override;

protected:
    ::media::Result<MediaNodeProcessResult> onProcess(MediaGraphExecutionContext& context) override;

private:
    std::unique_ptr<MediaCaptureInput> m_session;
    std::uint32_t m_buffers;
    bool m_copyVideoToGraph;
    std::optional<int> m_audioBlock;
    std::optional<std::uint64_t> m_generation;
    bool m_clockPublished = false;
    bool m_audioStarted = false;
    bool m_audioFirst = false;
    MediaBufferRef m_format;
    MediaBufferRef m_sourceCodec;
    struct PoolDeleter {
        void operator()(AVBufferPool* pool) const noexcept { av_buffer_pool_uninit(&pool); }
    };
    std::unique_ptr<AVBufferPool, PoolDeleter> m_retentionPool;
    struct CaptureTiming {
        using Clock = std::chrono::steady_clock;
        Clock::duration read{}, allocate{}, copy{}, release{}, peakLease{};
        Clock::time_point lastRelease{};
        Clock::duration peakBetweenLeases{};
        std::uint64_t frames{}, overPeriod{};
    } m_timing;
    std::chrono::nanoseconds m_framePeriod{};
    std::chrono::steady_clock::time_point m_pollDeadline;
};

} // namespace media::ffmpeg::graph
