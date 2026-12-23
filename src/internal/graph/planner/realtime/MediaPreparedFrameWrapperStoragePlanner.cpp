#include "internal/graph/planner/realtime/MediaPreparedFrameWrapperStoragePlanner.h"
#include "internal/graph/runtime/ffmpeg/FFmpegBufferFactory.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <new>

namespace media::ffmpeg::graph {
::media::Result<std::uint64_t> MediaPreparedFrameWrapperStoragePlanner::hardwareWrapperBytes(
    std::uint64_t maximumWrappers)
{
    using R = ::media::Result<std::uint64_t>;
    // publish() captures hardware readiness before wrapFrame(). Capture requires a
    // non-null hw_frames_ctx, so this contract selects HardwareFrameBuffer.
    // This charges only the raw wrapper/control allocation, not AVFrame or
    // readiness/attachment storage already covered by ownership components.
    auto geometry = FFmpegBufferFactory::frameAllocationGeometry(true);
    if (!geometry) return R::failure(geometry.error());
    auto unit = MediaPreparationMemoryResource::allocationFootprint(geometry.value().bytes, geometry.value().alignment);
    if (!unit) return R::failure(unit.error());
    return MediaCheckedArithmetic::multiply(unit.value(), maximumWrappers, "prepared frame wrapper bytes");
}

::media::Result<MediaPreparedFrameWrapperStoragePlan> MediaPreparedFrameWrapperStoragePlanner::plan(
    const MediaCompositionGraphTopology& topology, const MediaSourceLineageStoragePlan& lineage,
    const MediaVideoFrameProducerFacts& decoder, const std::optional<MediaVideoFrameProducerFacts>& filter)
try {
    using R = ::media::Result<MediaPreparedFrameWrapperStoragePlan>;
    const auto invalid = [](const char* message) { return R::failure(::media::ErrorInfo::invalidArgument(message)); };
    if (!mediaVideoFrameProducerMaximumExtendedReferences(decoder) ||
        !mediaVideoFrameProducerMatchesRole(decoder, MediaVideoFrameProducerRole::Decoder) ||
        (filter && (!mediaVideoFrameProducerMaximumExtendedReferences(*filter) ||
            !mediaVideoFrameProducerMatchesRole(*filter, MediaVideoFrameProducerRole::Filter))))
        return invalid("Prepared frame wrappers require admitted hardware producer contracts");
    const MediaSourceLineageAllocationCost* frames = nullptr;
    for (const auto& allocation : lineage.allocations) {
        if (allocation.family != MediaSourceLineageAllocationFamily::FrameWrapper) continue;
        if (frames) return invalid("Prepared frame wrappers have repeated lineage families");
        frames = &allocation;
    }
    if (!frames || frames->rootIndices.empty()) return invalid("Prepared frame wrappers lack creator roots");
    MediaPreparedFrameWrapperStoragePlan result{lineage.sourceIndex, 0, 0, 0,
        filter ? std::optional<std::uint64_t>{0} : std::nullopt};
    std::size_t decoderConstructions = 0, filterConstructions = 0;
    for (const auto index : frames->rootIndices) {
        if (index >= lineage.roots.size()) return invalid("Prepared frame wrapper root index is absent");
        const auto& root = lineage.roots[index];
        if (root.creatorPosition >= topology.positions.size())
            return invalid("Prepared frame wrapper root is outside its topology");
        const auto& creator = topology.positions[root.creatorPosition];
        if (creator.source != lineage.sourceIndex ||
            (creator.kind != MediaNodeKind::VideoDecode && creator.kind != MediaNodeKind::VideoFilter) ||
            (root.role != MediaSourceLineageRootRole::FrameHolder && root.role != MediaSourceLineageRootRole::Construction))
            return invalid("Prepared frame wrapper root lacks an admitted creator");
        if (root.role == MediaSourceLineageRootRole::Construction) {
            if (root.maximumReferences != 1 || root.holder)
                return invalid("Prepared frame wrapper construction must be serial");
            if (creator.kind == MediaNodeKind::VideoDecode) ++decoderConstructions;
            else ++filterConstructions;
        } else {
            // A reachable zero-count holder is structural evidence for later
            // capacity evaluation; serial construction remains exactly one.
            if (!root.holder || !root.holder->projectionSlot ||
                root.holder->maximumReferences != root.maximumReferences ||
                (creator.kind == MediaNodeKind::VideoFilter && !result.filterReferences))
                return invalid("Prepared frame wrapper holder differs from producer evidence");
            auto& references = creator.kind == MediaNodeKind::VideoDecode
                ? result.decoderReferences : *result.filterReferences;
            auto retained = MediaCheckedArithmetic::add(references, root.maximumReferences,
                "prepared frame producer references");
            if (!retained) return R::failure(retained.error());
            references = retained.value();
        }
        auto total = MediaCheckedArithmetic::add(result.maximumWrappers, root.maximumReferences, "prepared frame wrapper roots");
        if (!total) return R::failure(total.error());
        result.maximumWrappers = total.value();
    }
    if (decoderConstructions != 1 || filterConstructions != (filter ? 1u : 0u))
        return invalid("Prepared frame wrapper producers differ from readiness membership");
    auto bytes = hardwareWrapperBytes(result.maximumWrappers);
    if (!bytes) return R::failure(bytes.error());
    result.preparationBytes = bytes.value();
    return R::success(std::move(result));
} catch (const std::bad_alloc&) {
    return ::media::Result<MediaPreparedFrameWrapperStoragePlan>::failure(
        ::media::ErrorInfo::allocationFailed("prepared frame wrapper planning"));
}
}
