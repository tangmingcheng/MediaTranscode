#pragma once

#include "internal/graph/model/MediaVideoDisplayGridPlan.h"
#include "internal/graph/planner/realtime/MediaGraphPayloadResidencePlanner.h"

namespace media::ffmpeg::graph {

struct MediaVideoRegistryResidence final {
    MediaNodeId node;
    std::size_t capacity;
};

// Registry allocations and pixel credits are separate ledger entries. This
// projection charges the immutable metadata reachable from those owners.
class MediaVideoDisplayGridStoragePlanner final {
public:
    static ::media::Result<std::uint64_t> plan(
        const MediaGraph& graph, MediaNodeId rate, const MediaVideoDisplayGridPlan& grid,
        const MediaGraphPayloadResidenceFacts& holders, std::span<const MediaVideoRegistryResidence> registries);
};

} // namespace media::ffmpeg::graph
