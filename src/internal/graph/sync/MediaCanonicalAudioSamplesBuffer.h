#pragma once

#include "internal/graph/runtime/storage/MediaImmutableArray.h"

#include "internal/graph/runtime/buffer/MediaBuffer.h"

#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "internal/graph/sync/MediaCanonicalAudioSampleInterval.h"
#include "internal/graph/sync/MediaCanonicalLineage.h"
#include "internal/graph/sync/lineage/MediaAudioIntervalAccumulator.h"

namespace media::ffmpeg::graph {

class MediaCanonicalAudioSamplesBuffer final : public MediaBuffer {
public:
    static ::media::Result<MediaBufferRef> create(
        MediaBufferRef media,
        std::shared_ptr<const MediaCanonicalLineage> lineage,
        MediaCanonicalAudioSampleInterval interval);
    static ::media::Result<MediaBufferRef> create(
        MediaBufferRef media,
        std::span<const MediaAudioIntervalFragment> fragments);
    MediaBufferType type() const noexcept override;
    std::optional<std::uint64_t> payloadFootprintBytes() const noexcept override
    { return m_media->payloadFootprintBytes(); }
    const MediaBufferRef& media() const noexcept { return m_media; }
    const std::shared_ptr<const MediaCanonicalLineage>& lineage() const noexcept { return m_lineage; }
    const MediaCanonicalAudioSampleInterval& interval() const noexcept { return m_interval; }
    std::span<const MediaAudioIntervalFragment> fragments() const noexcept { return m_fragments.view(); }
private:
    MediaCanonicalAudioSamplesBuffer(MediaBufferRef media,
        MediaImmutableArray<MediaAudioIntervalFragment> fragments);
    MediaBufferRef m_media;
    std::shared_ptr<const MediaCanonicalLineage> m_lineage;
    MediaCanonicalAudioSampleInterval m_interval;
    MediaImmutableArray<MediaAudioIntervalFragment> m_fragments;
};

} // namespace media::ffmpeg::graph
