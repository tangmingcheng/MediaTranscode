#pragma once

#include "internal/graph/time/MediaRunningTime.h"

#include <cstdint>

namespace media::ffmpeg::graph {

struct MediaPlaybackEpoch final {
    MediaRunningTime sourceStart;
    MediaRunningTime masterRelease;
    std::uint64_t generation;
    MediaRunningTime startupPresentationAdvance;

    ::media::Result<MediaRunningTime> mapCanonicalToMaster(
        MediaRunningTime canonicalTime) const noexcept
    {
        auto fromStart = canonicalTime.checkedSubtract(sourceStart);
        if (!fromStart) return fromStart;
        return masterRelease.checkedAdd(fromStart.value());
    }

    bool operator==(const MediaPlaybackEpoch&) const = default;
};

} // namespace media::ffmpeg::graph
