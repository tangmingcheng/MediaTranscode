#pragma once

#include "internal/graph/runtime/MediaNodeProcessResult.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "media_transcode/Result.h"

#include <optional>
#include <atomic>

namespace media::ffmpeg::graph {

class MediaChannel;
class MediaGraphExecutionContext;

enum class MediaMuxCompletionIntent { EndOfInput, RequestedStop };

struct MediaMuxSessionPollResult final {
    bool progressed;
    std::optional<MediaNodeProcessResult::DeadlineWait> nextWait;
    MediaBufferRef output;
};

class MediaMuxSession {
public:
    virtual ~MediaMuxSession() = default;

    // The owning node retains the flag until after session destruction.
    void bindInterrupt(const std::atomic_bool& flag) noexcept { m_interrupt = &flag; }

    virtual ::media::Status bindResource(MediaGraphExecutionContext& context,
                                         const MediaBufferRef& buffer) = 0;
    virtual ::media::Status bindStreamConfig(MediaGraphExecutionContext& context,
                                             const MediaBufferRef& buffer) = 0;
    virtual ::media::Status write(MediaGraphExecutionContext& context,
                                  const MediaBufferRef& buffer) = 0;
    virtual ::media::Result<MediaMuxSessionPollResult> poll(
        MediaGraphExecutionContext& context, const MediaChannel* packetInput) = 0;
    virtual bool hasPendingOutput() const noexcept = 0;
    virtual bool bindingsReady() const noexcept = 0;
    virtual ::media::Status flush(MediaGraphExecutionContext& context) = 0;
    // EOF requires a complete active mux. Requested stop may cancel only clean
    // unactivated preparation; neither intent may erase a recorded failure.
    virtual ::media::Status finish(MediaGraphExecutionContext& context,
        MediaMuxCompletionIntent intent) = 0;
    virtual void abort() noexcept = 0;

protected:
    bool interrupted() const noexcept { return m_interrupt && m_interrupt->load(); }

private:
    const std::atomic_bool* m_interrupt = nullptr;
};

} // namespace media::ffmpeg::graph
