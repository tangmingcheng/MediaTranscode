#pragma once

#include <string>

namespace media::ffmpeg::graph {

struct MediaRtspPublicationPlan final {
    std::string url;
    friend bool operator==(const MediaRtspPublicationPlan&, const MediaRtspPublicationPlan&) = default;
};

} // namespace media::ffmpeg::graph
