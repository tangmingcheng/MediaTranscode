#pragma once

#include "internal/graph/model/MediaTimeDescriptor.h"
#include "internal/graph/sync/MediaCanonicalLineage.h"
#include "internal/graph/sync/lineage/MediaVideoDisplayLineage.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace media::ffmpeg::graph {

struct MediaVideoGridBoundary final {
    std::int64_t pts;
    MediaRunningTime presentation;
};

::media::Result<std::shared_ptr<const MediaCanonicalLineage>>
deriveMediaVideoLineage(
    const MediaCanonicalLineage& source,
    std::int64_t sourcePts,
    std::int64_t outputPts,
    std::int64_t outputDuration,
    MediaRational timeBase);

::media::Result<std::shared_ptr<const MediaCanonicalLineage>>
deriveMediaVideoLineage(
    const MediaVideoDisplayLineage& display,
    std::int64_t outputPts, std::int64_t nextPts, MediaRational timeBase,
    const std::optional<MediaVideoGridBoundary>& previousEnd,
    std::string_view outputIdentity, MediaOutputAccessUnitSequence sequence,
    MediaVideoCanvasRectangle rectangle);

} // namespace media::ffmpeg::graph
