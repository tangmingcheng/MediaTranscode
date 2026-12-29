#include "internal/graph/sync/lineage/MediaVideoLineageStagePreparation.h"

#include "internal/graph/nodes/MediaRequiredNodeOptions.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/planner/video/MediaVideoDisplayGridPlanner.h"
#include <charconv>
#include <new>
#include <utility>
#include <string>

namespace media::ffmpeg::graph {

::media::Result<std::optional<std::size_t>>
prepareMediaVideoLineageStageCapacity(
    const MediaNode& node,
    std::string_view expectedIdentity)
{
    const bool hasCapacity = node.options.has("video.lineage.capacity");
    const bool hasIdentity = node.options.has("video.lineage.identity");
    if (!hasCapacity && !hasIdentity) {
        return ::media::Result<std::optional<std::size_t>>::success(std::nullopt);
    }
    if (!hasCapacity || !hasIdentity || expectedIdentity.empty() ||
        node.options.value("video.lineage.identity") != expectedIdentity) {
        return ::media::Result<std::optional<std::size_t>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Video lineage stage requires complete exact planner identity and capacity"));
    }

    const std::string capacityText =
        node.options.value("video.lineage.capacity");
    std::size_t capacity = 0;
    const auto parsed = std::from_chars(
        capacityText.data(), capacityText.data() + capacityText.size(), capacity);
    if (parsed.ec != std::errc{} ||
        parsed.ptr != capacityText.data() + capacityText.size() ||
        capacity == 0) {
        return ::media::Result<std::optional<std::size_t>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Video lineage stage requires positive planned capacity"));
    }
    return ::media::Result<std::optional<std::size_t>>::success(capacity);
}

::media::Result<std::optional<MediaVideoDisplayGridPlan>>
prepareMediaVideoDisplayGrid(const MediaNode& node)
{
    using Result = ::media::Result<std::optional<MediaVideoDisplayGridPlan>>;
    const auto* options = &node.options;
    const auto product = options->value("video.framerate.input_product");
    if (product != "source_display_point") {
        const bool synchronized = options->has("video.lineage.capacity");
        if ((synchronized ? product != "canonical_interval" : options->has("video.framerate.input_product")) ||
            options->has("video.framerate.output_identity") || options->has("video.framerate.input_clock_rate") ||
            options->has("video.framerate.maximum_pending_frames"))
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "Video frame-rate input differs from its lineage declaration"));
        return Result::success(std::nullopt);
    }
    const auto identity = requiredNodeOption(options, "VideoFrameRateNode", "video.framerate.output_identity");
    const auto clock = requiredPositiveIntNodeOption(options, "VideoFrameRateNode", "video.framerate.input_clock_rate");
    const auto pending = requiredPositiveIntNodeOption(options, "VideoFrameRateNode", "video.framerate.maximum_pending_frames");
    if (!identity) return Result::failure(identity.error());
    if (!clock) return Result::failure(clock.error());
    if (!pending) return Result::failure(pending.error());
    if (!options->has("video.lineage.capacity") || options->value("video.framerate.bound_duplication_gap") != "1")
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video display grid needs lineage and a duplication bound"));
    const auto positive = [&](const char* key) {
        return requiredPositiveIntNodeOption(options, "VideoFrameRateNode", key);
    };
    const auto fpsNum = positive(MediaTranscodeOptionKey::VideoFpsNum);
    const auto fpsDen = positive(MediaTranscodeOptionKey::VideoFpsDen);
    const auto gapNum = positive("video.framerate.maximum_duplication_gap_num");
    const auto gapDen = positive("video.framerate.maximum_duplication_gap_den");
    if (!fpsNum) return Result::failure(fpsNum.error());
    if (!fpsDen) return Result::failure(fpsDen.error());
    if (!gapNum) return Result::failure(gapNum.error());
    if (!gapDen) return Result::failure(gapDen.error());
    auto grid = planMediaVideoDisplayGrid(identity.value(), clock.value(),
        {gapNum.value(), gapDen.value()}, {fpsNum.value(), fpsDen.value()});
    if (!grid) return Result::failure(grid.error());
    if (grid.value().maximumPendingFrames != static_cast<std::size_t>(pending.value()))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video display grid pending bound differs from the planned cadence"));
    return Result::success(std::move(grid).value());
}

::media::Result<std::shared_ptr<MediaCodecLineageRegistry>>
prepareMediaVideoLineageStage(
    const MediaNode& node,
    std::string_view expectedIdentity,
    MediaLineageAllocationScope allocation)
{
    using Registry = MediaCodecLineageRegistry;
    using Prepared = ::media::Result<std::shared_ptr<Registry>>;
    auto capacity = prepareMediaVideoLineageStageCapacity(node, expectedIdentity);
    if (!capacity) return Prepared::failure(capacity.error());
    if (!capacity.value()) return Prepared::success(nullptr);
    auto registry = Registry::create(*capacity.value(), allocation);
    if (!registry) return Prepared::failure(registry.error());
    try {
        if (std::holds_alternative<MediaPreparedLineageAllocation>(allocation))
            return Prepared::success(std::allocate_shared<Registry>(
                MediaLineageAllocator<Registry>{std::move(allocation)}, std::move(registry).value()));
        return Prepared::success(std::make_shared<Registry>(std::move(registry).value()));
    } catch (const std::bad_alloc&) {
        return Prepared::failure(::media::ErrorInfo::allocationFailed(
            "Failed to allocate video lineage registry owner"));
    }
}

} // namespace media::ffmpeg::graph
