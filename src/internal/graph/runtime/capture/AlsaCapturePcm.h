#pragma once

#ifdef __linux__
#include "media_transcode/Result.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include <memory>
#include <string>

namespace media::ffmpeg::graph {

class AlsaCapturePcm {
public:
    static Result<std::unique_ptr<AlsaCapturePcm>> open(const std::string& device, int sourceRate);
    virtual Result<void> start() = 0;
    virtual Result<FramePtr> read(int maxSamples) = 0;
    virtual int periodSamples() const noexcept = 0;
    virtual unsigned channels() const noexcept = 0;
    virtual ~AlsaCapturePcm() = default;
};

} // namespace media::ffmpeg::graph
#endif
