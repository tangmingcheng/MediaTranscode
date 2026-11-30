#include "internal/graph/planner/realtime/MediaTsMuxQueueStoragePlan.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "internal/graph/runtime/resource/MediaNetworkMemoryResource.h"
#include "internal/graph/protocol/mpegts/MediaTsTransportPacketizer.h"

namespace media::ffmpeg::graph {
::media::Result<MediaTsMuxQueueStoragePlan> MediaTsMuxQueueStoragePlanner::plan(
    std::uint64_t maximumQueuedBytes)
{
    using Result = ::media::Result<MediaTsMuxQueueStoragePlan>;
    // The adapter drains staged batches before polling another media prefix.
    // A maintenance publication stages one batch for each due PSI/PCR series.
    constexpr auto slots = MediaTsTransportPacketizer::maintenancePreparationSlots();
    if (maximumQueuedBytes < 188)
        return Result::failure(::media::ErrorInfo::invalidArgument("TS mux queue requires room for a complete transport packet"));
    auto bytes = MediaNetworkMemoryResource::allocationFootprint(
        static_cast<std::size_t>(slots) * sizeof(MediaBufferRef), alignof(MediaBufferRef));
    if (!bytes) return Result::failure(bytes.error());
    return Result::success({maximumQueuedBytes, static_cast<std::size_t>(slots), bytes.value()});
}
::media::Status MediaTsMuxQueueStoragePlanner::validate(const MediaTsMuxQueueStoragePlan& product)
{
    auto expected = plan(product.maximumQueuedBytes);
    if (!expected) return ::media::Status::failure(expected.error());
    if (expected.value() != product) return ::media::Status::failure(
        ::media::ErrorInfo::invalidArgument("TS mux queue storage differs from its exact allocation geometry"));
    return ::media::Status::success();
}
} // namespace media::ffmpeg::graph
