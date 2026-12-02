#pragma once

namespace media::ffmpeg::graph {
class MediaWindowsFfmpegDependencyIdentity final {
public:
    static bool matchesRuntime() noexcept;
};
}
