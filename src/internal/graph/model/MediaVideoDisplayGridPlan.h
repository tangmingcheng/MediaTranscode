#pragma once

#include <cstddef>
#include <string>

namespace media::ffmpeg::graph {

// Converts ordered decoded display points into canonical output intervals.
struct MediaVideoDisplayGridPlan final {
    std::string outputIdentity;
    int inputClockRate;
    std::size_t maximumPendingFrames;

    bool operator==(const MediaVideoDisplayGridPlan&) const = default;
};

} // namespace media::ffmpeg::graph
