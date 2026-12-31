#pragma once

#include "internal/graph/runtime/storage/MediaLineageAllocationScope.h"

namespace media::ffmpeg::graph {

// Runtime dependency shared by source-frame processors. The source registrar
// binds it before execution; display identity remains independent of storage.
class MediaSourceReferenceAllocation {
public:
    ::media::Status bindSourceReferenceAllocation(MediaLineageAllocationScope allocation);
protected:
    ~MediaSourceReferenceAllocation() = default;
    void freezeSourceReferenceResource() noexcept { m_frozen = true; }
    // Pixel-readiness references require a prepared owner. Identity metadata
    // follows the explicit allocation domain of the consuming source.
    std::pmr::memory_resource* sourceLineageResource() const noexcept { return m_lineage; }
    const std::shared_ptr<MediaPreparationMemoryResource>& sourceReferenceResource() const noexcept
    { return m_resource; }
private:
    std::shared_ptr<MediaPreparationMemoryResource> m_resource;
    std::pmr::memory_resource* m_lineage = nullptr;
    bool m_frozen = false;
};

} // namespace media::ffmpeg::graph
