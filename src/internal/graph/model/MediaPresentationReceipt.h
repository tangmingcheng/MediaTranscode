#pragma once

#include "internal/graph/time/MediaSteadyClock.h"
#include <optional>

namespace media::ffmpeg::graph {

// One receipt per attempt. A later window reveal or framebuffer retirement
// can fail after the platform has accepted the frame. Neither proves scanout.
struct MediaPresentationReceipt final {
    std::optional<std::int64_t> acceptedAtNs;
    bool completed{};

    void accept() noexcept { acceptedAtNs = mediaSteadyClockNowNs(); }
};

} // namespace media::ffmpeg::graph
