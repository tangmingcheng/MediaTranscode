#pragma once

#include "internal/graph/model/MediaPacketSourceTiming.h"
#include "internal/graph/nodes/FFmpegNodeRuntime.h"
#include "internal/graph/nodes/sync/MediaAvSyncControlGenerationContract.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/sync/lineage/MediaCanonicalAudioSourceTimeline.h"

#include "internal/graph/model/MediaStartupSharedObjectPlan.h"
#include <optional>
#include <string>

namespace media::ffmpeg::graph {

class MediaAvSyncGroupRuntime;
struct MediaAvStartupAccessUnit;

class MediaCanonicalInputNode final : public FFmpegNodeRuntime {
public:
    MediaCanonicalInputNode(MediaNodeId nodeId, MediaStartupSharedObjectPlan envelopeStorage);
    static MediaNodeKind staticKind() noexcept;
    ::media::Status stop(MediaGraphExecutionContext& context) override;
    void abort(MediaGraphExecutionContext& context) noexcept override;

protected:
    ::media::Result<MediaOutputCommitReservation>
    reserveOutputCommit(const MediaBufferRef& buffer) const override;
    ::media::Result<MediaNodeProcessResult> onProcess(
        MediaGraphExecutionContext& context) override;

private:
    enum class DurationMode {
        MappedSourceTiming,
        CaptureFrame,
        RawPacketTimeBase,
        PlannedAudioSamples,
        AccessUnitPoint
    };
    ::media::Status configure(MediaGraphExecutionContext& context);
    ::media::Result<MediaRunningTime> durationFor(
        const MediaBufferRef& packet) const;
    ::media::Result<std::uint32_t> audioSampleCountFor(
        const MediaBufferRef& packet) const;
    ::media::Result<MediaNodeProcessResult> publishStartupUnit(
        MediaGraphExecutionContext& context, MediaBufferRef media, MediaAvStartupAccessUnit unit);
    void resetState() noexcept;
    MediaStartupSharedObjectPlan m_envelopeStorage;
    std::optional<MediaScheduledStream> m_stream;
    std::optional<MediaDecodeOrderMode> m_decodeOrder;
    bool m_keyTraceEmitted = false;
    std::string m_sourceIdentity;
    std::optional<std::uint64_t> m_generation;
    std::uint64_t m_nextSequence = 1;
    int m_audioSampleRate = 0;
    std::uint32_t m_audioSampleCount = 0;
    std::optional<DurationMode> m_durationMode;
    std::optional<MediaCanonicalAudioSourceTimeline> m_audioTimeline;
    std::shared_ptr<MediaAvSyncGroupRuntime> m_syncGroup;
    std::uint64_t m_initialGeneration = 0;
    std::optional<MediaControlGenerationPolicy>
        m_controlGenerationPolicy;
};

} // namespace media::ffmpeg::graph
