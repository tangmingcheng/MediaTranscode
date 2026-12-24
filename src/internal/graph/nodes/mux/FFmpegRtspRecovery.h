#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "media_transcode/Result.h"

#include <chrono>
#include <string>
#include <vector>

namespace media::ffmpeg::graph {

struct RtspRecoveryOptions final {
    std::string transport;
    std::chrono::nanoseconds ioBudget;
};

// Confined to the mux worker. Never retains packets or a live encoder.
class FFmpegRtspRecovery final {
public:
    explicit FFmpegRtspRecovery(RtspRecoveryOptions options);
    ::media::Status snapshot(const AVFormatContext& context);
    ::media::Result<::media::ffmpeg::OutputFormatContextPtr> reopen() const;
    bool retryable(int error) const noexcept;
    void disconnected(const ::media::ErrorInfo& error);
    void resumed();
    bool waiting() const noexcept { return m_waiting; }
    void beginIo() noexcept;
    bool expired() const noexcept;

private:
    struct Track {
        ::media::ffmpeg::CodecParametersPtr parameters;
        AVRational timeBase;
        AVRational averageRate;
        AVRational frameRate;
    };
    RtspRecoveryOptions m_options;
    std::string m_url;
    std::vector<Track> m_tracks;
    std::chrono::steady_clock::time_point m_started;
    bool m_waiting = false;
};

} // namespace media::ffmpeg::graph
