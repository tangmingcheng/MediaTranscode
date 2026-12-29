#include "internal/graph/runtime/resource/MediaSourceReferenceAllocation.h"

namespace media::ffmpeg::graph {

::media::Status MediaSourceReferenceAllocation::bindSourceReferenceAllocation(
    MediaLineageAllocationScope allocation)
{
    auto* lineage = MediaLineageAllocator<std::byte>{allocation}.resource();
    if (!lineage || m_lineage || m_frozen)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Source frame processor requires one allocation owner bound before start"));
    if (auto* prepared = std::get_if<MediaPreparedLineageAllocation>(&allocation))
        m_resource = std::move(prepared->resource);
    m_lineage = lineage;
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
