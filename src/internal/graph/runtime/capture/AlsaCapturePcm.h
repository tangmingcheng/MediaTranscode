#pragma once

#ifdef __linux__
#include "media_transcode/Result.h"
#include <memory>
#include <string>

namespace media::ffmpeg::graph {

class AlsaCapturePcm {
public:
    static Result<std::unique_ptr<AlsaCapturePcm>> open(const std::string& device);
    virtual ~AlsaCapturePcm() = default;
};

} // namespace media::ffmpeg::graph
#endif
