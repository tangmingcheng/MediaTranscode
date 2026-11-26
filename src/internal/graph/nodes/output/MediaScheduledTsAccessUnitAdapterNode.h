#pragma once

#include "internal/graph/nodes/FFmpegNodeRuntime.h"
#include "internal/graph/sync/MediaOwnerThreadGenerationPurge.h"
#include "internal/graph/protocol/MediaProtocolOutputRuntimeAuthority.h"
#include "internal/graph/sync/MediaProtocolOutputGenerationState.h"

#include <optional>
#include <memory>
#include <string_view>

namespace media::ffmpeg::graph {

struct MediaProjectMpegTsRuntimeOutputPlan;
class MediaAvSyncGroupRuntime;
class MediaAvGenerationPurgeTarget;
class MediaScheduledTsAdapterGenerationState final
    : public MediaProtocolOutputGenerationSessionState {
private:
    friend class MediaScheduledTsAccessUnitAdapterNode;
    void resetForGenerationPurge() noexcept override
    {
        activation.reset();
        outputPlan.reset();
        pendingCommitGeneration.reset();
    }

    std::optional<MediaProtocolOutputActivation> activation;
    std::shared_ptr<const MediaProjectMpegTsRuntimeOutputPlan> outputPlan;
    std::optional<std::uint64_t> pendingCommitGeneration;
};

class MediaScheduledTsAccessUnitAdapterNode final : public FFmpegNodeRuntime {
public:
    MediaScheduledTsAccessUnitAdapterNode(MediaNodeId nodeId,
        MediaProtocolOutputSessionKey sessionKey,
        MediaTranscodeStreamSet streamSet,
        std::shared_ptr<MediaProtocolOutputRuntimeAuthority> authority);
    static MediaNodeKind staticKind() noexcept;
    static constexpr std::string_view generationPurgeIdentity() noexcept
    {
        return "scheduled_ts_adapter_generation_state";
    }
    std::shared_ptr<MediaAvGenerationPurgeTarget>
    generationPurgeTarget() const noexcept;
    ::media::Status start(MediaGraphExecutionContext& context) override;
    ::media::Result<MediaNodeProcessResult> process(MediaGraphExecutionContext& context) override;
    ::media::Status flush(MediaGraphExecutionContext& context) override;
    ::media::Status stop(MediaGraphExecutionContext& context) override;
    void abort(MediaGraphExecutionContext& context) noexcept override;

protected:
    ::media::Result<MediaNodeProcessResult> onProcess(
        MediaGraphExecutionContext& context) override;
    ::media::Result<MediaOutputCommitReservation>
    reserveOutputCommit(const MediaBufferRef& buffer) const override;
    ::media::Status commitReservedOutput(
        const MediaBufferRef& buffer) override;

private:
    void resetState() noexcept;
    MediaProtocolOutputSessionKey m_sessionKey;
    MediaTranscodeStreamSet m_streamSet;
    std::shared_ptr<MediaProtocolOutputRuntimeAuthority> m_authority;
    std::shared_ptr<MediaScheduledTsAdapterGenerationState>
        m_generationSession;
    std::shared_ptr<MediaProtocolOutputGenerationState> m_generationState;
    std::shared_ptr<MediaOwnerThreadGenerationPurge> m_generationPurge = std::make_shared<MediaOwnerThreadGenerationPurge>();
    std::optional<MediaAvGenerationPurge> m_completedPurge;
    std::optional<MediaProtocolOutputActivation>& m_activation;
    std::shared_ptr<const MediaProjectMpegTsRuntimeOutputPlan>& m_outputPlan;
    std::optional<std::uint64_t>& m_pendingCommitGeneration;
};

} // namespace media::ffmpeg::graph
