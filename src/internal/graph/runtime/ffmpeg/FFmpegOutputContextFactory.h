#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "media_transcode/Result.h"

#include <string>

namespace media::ffmpeg::graph {

class FFmpegOutputContextFactory final {
public:
    static ::media::Result<::media::ffmpeg::OutputFormatContextPtr> open(
        const std::string& url, const std::string& formatName, const std::string& transport);
};

} // namespace media::ffmpeg::graph
