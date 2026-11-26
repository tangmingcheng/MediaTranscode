#pragma once

#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"

#include "internal/graph/protocol/mpegts/MediaTsVideoAccessUnitFramer.h"

#include <cstdint>
#include <span>

namespace media::ffmpeg::graph {

struct MediaTsAccessUnitView final {
    std::span<const std::uint8_t> payload;
    MediaScheduledStream stream;
    std::uint64_t generation;
    MediaRunningTime presentationOnMaster;
    MediaRunningTime dispatchOnMaster;
    MediaRunningTime emitOnMaster;
    bool randomAccess;
    const MediaTsValidatedVideoPayload* videoPayload;
};

} // namespace media::ffmpeg::graph
