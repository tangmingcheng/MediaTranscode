#pragma once

#include "internal/graph/nodes/FFmpegNodeRuntime.h"
#include "internal/graph/nodes/sync/MediaAvSyncControlGenerationContract.h"
#include "internal/graph/nodes/sync/MediaLockedPacketGateClassification.h"
#include "internal/graph/sync/MediaAvSyncGroupKey.h"
#include "internal/graph/sync/startup/MediaInitialClockAcquisitionDeadline.h"
#include "internal/graph/time/MediaRunningTime.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace media::ffmpeg::graph {

class MediaAvSyncGroupRuntime;

class MediaLockedPacketGateNode final : public FFmpegNodeRuntime {
public:
    explicit MediaLockedPacketGateNode(MediaNodeId nodeId);
    static MediaNodeKind staticKind() noexcept;
    ::media::Status stop(MediaGraphExecutionContext& context) override;
    void abort(MediaGraphExecutionContext& context) noexcept override;

protected:
    ::media::Result<std::optional<MediaNodeProcessResult>> processControlBeforeOutput(
        MediaGraphExecutionContext& context, bool allowClock, bool& progressed) override;
    ::media::Result<MediaOutputCommitReservation>
    reserveOutputCommit(const MediaBufferRef& buffer) const override;
    ::media::Result<MediaNodeProcessResult> onProcess(
        MediaGraphExecutionContext& context) override;

private:
    ::media::Status configure(MediaGraphExecutionContext& context);
    ::media::Result<MediaLockedPacketGateDisposition> acceptClock(
        const MediaBufferRef& buffer);
    ::media::Result<MediaLockedPacketGateDisposition>
    classifyLockedGeneration(std::uint64_t generation,
                             bool acceptingInitialClock = false);
    ::media::Result<std::uint64_t> packetGeneration(
        const MediaBufferRef& buffer) const;
    ::media::Result<MediaNodeProcessResult> processInput(
        MediaGraphExecutionContext& context,
        MediaBufferRef buffer);
    ::media::Status processPacket(MediaGraphExecutionContext& context,
                                  MediaBufferRef buffer);
    ::media::Status retainPendingInput(MediaBufferRef buffer);
    const char* mediaPort() const noexcept;
    void resetState() noexcept;

    std::optional<std::uint64_t> m_lockedGeneration;
    std::optional<MediaAvSyncGroupKey> m_syncGroupKey;
    std::shared_ptr<MediaAvSyncGroupRuntime> m_syncGroup;
    std::optional<MediaInitialClockAcquisitionDeadline> m_acquisitionDeadline;
    MediaBufferRef m_pendingInput;
    MediaStreamKind m_streamKind = MediaStreamKind::Unknown;
    std::uint64_t m_initialGeneration = 0;
    std::optional<MediaControlGenerationPolicy>
        m_controlGenerationPolicy;
    bool m_configured = false;
};

} // namespace media::ffmpeg::graph
