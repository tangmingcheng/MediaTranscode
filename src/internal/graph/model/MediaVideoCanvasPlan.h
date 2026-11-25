#pragma once

#include "internal/graph/model/MediaVideoColorRangeFact.h"
#include "internal/graph/model/MediaGraphTypes.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace media::ffmpeg::graph {

inline constexpr std::size_t MaximumFixedCanvasTiles = 4;

struct MediaVideoCanvasRectangle final {
    int x;
    int y;
    int width;
    int height;
};

// Allocation readback from a frame obtained from the prepared encoder pool.
struct MediaVideoCanvasAllocation final {
    std::uint64_t surfaceBytes;
    std::uint64_t stagingBytes;
};

struct MediaVideoCanvasGeometry final {
    AVPixelFormat hardwareFormat;
    AVPixelFormat softwareFormat;
    int width;
    int height;
    MediaVideoColorRangeFact effectiveColorRange;
    std::vector<MediaVideoCanvasRectangle> tiles;
    MediaRational sampleAspectRatio;
    bool tilesCoverCanvas;
};

struct MediaVideoCanvasStorage final {
    std::size_t surfaceCount;
    std::uint64_t maximumSurfaceBytes;
    std::uint64_t maximumStagingBytes;
    std::size_t maximumHeaderCount;
};

struct MediaVideoCanvasPlan final {
    MediaVideoCanvasGeometry geometry;
    MediaVideoCanvasStorage storage;
};

} // namespace media::ffmpeg::graph
