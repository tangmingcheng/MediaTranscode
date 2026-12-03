#pragma once

#include "internal/graph/nodes/mux/MediaMuxSession.h"
#include "internal/graph/protocol/mpegts/MediaTsMaterializedStreamConfig.h"
#include "internal/graph/protocol/mpegts/MediaTsMuxPlan.h"
#include "internal/graph/protocol/mpegts/MediaTsOutputClockGenerator.h"
#include "internal/graph/protocol/MediaProtocolOutputRuntimeAuthority.h"
#include "internal/graph/sync/MediaProtocolOutputGenerationState.h"
#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"

#include <memory>
#include <optional>
#include <atomic>

namespace media::ffmpeg::graph {

class MediaOutputByteSink;
class MediaAvGenerationPurgeTarget;
class MediaProtocolOutputGenerationState;
class MediaTsMuxSession;
class MediaNodeWakeup;
class MediaWireGlobalSequenceState;
struct MediaProjectMpegTsRuntimeOutputPlan;

class ProjectMpegTsGenerationSessionState final
    : public MediaProtocolOutputGenerationSessionState {
public:
    ProjectMpegTsGenerationSessionState();
    ~ProjectMpegTsGenerationSessionState() override;

private:
    friend class ProjectMpegTsMuxSessionAdapter;
    void resetForGenerationPurge() noexcept override;

    enum class State : std::uint8_t {
        Acquiring,
        Active,
        Finished,
        Poisoned,
        CancelledBeforeActivation
    };
    enum class TimelineState : std::uint8_t {
        Dormant,
        StartupMaintenancePending,
        AwaitingFirstAccessUnit,
        MediaTimelineActive
    };
    State state = State::Acquiring;
    bool inputGenerationEnded = false;
    std::shared_ptr<const MediaProjectMpegTsRuntimeOutputPlan> outputPlan;
    std::shared_ptr<MediaWireGlobalSequenceState> transport;
    std::optional<MediaTsPrefixServicePlan> prefixService;
    std::optional<MediaProtocolOutputActivation> activation;
    std::optional<MediaProtocolOutputSessionKey> plannedSession;
    std::optional<MediaTranscodeStreamSet> streamSet;
    std::unique_ptr<MediaTsMuxSession> session;
    std::optional<MediaRunningTime> nextTransportDeadline;
    std::optional<MediaRunningTime> latestAcceptedEmission;
    TimelineState timelineState = TimelineState::Dormant;
    std::atomic<std::uint64_t> generation{0};
};

struct ProjectMpegTsGenerationAuthority final {
    static ::media::Result<ProjectMpegTsGenerationAuthority> create(
        std::shared_ptr<MediaProtocolOutputGenerationState> generationState,
        std::shared_ptr<ProjectMpegTsGenerationSessionState>
            generationSession,
        std::shared_ptr<MediaProtocolOutputRuntimeAuthority> outputAuthority);

    const std::shared_ptr<MediaProtocolOutputGenerationState>&
    generationState() const noexcept;
    const std::shared_ptr<ProjectMpegTsGenerationSessionState>&
    generationSession() const noexcept;
    const std::shared_ptr<MediaProtocolOutputRuntimeAuthority>&
    outputAuthority() const noexcept;

private:
    ProjectMpegTsGenerationAuthority(
        std::shared_ptr<MediaProtocolOutputGenerationState> generationState,
        std::shared_ptr<ProjectMpegTsGenerationSessionState>
            generationSession,
        std::shared_ptr<MediaProtocolOutputRuntimeAuthority> outputAuthority);

    std::shared_ptr<MediaProtocolOutputGenerationState> m_generationState;
    std::shared_ptr<ProjectMpegTsGenerationSessionState>
        m_generationSession;
    std::shared_ptr<MediaProtocolOutputRuntimeAuthority> m_outputAuthority;
};

class ProjectMpegTsMuxSessionAdapter final : public MediaMuxSession {
public:
    explicit ProjectMpegTsMuxSessionAdapter(
        ProjectMpegTsGenerationAuthority authority,
        std::shared_ptr<MediaNodeWakeup> producerWakeup);
    ~ProjectMpegTsMuxSessionAdapter() override;

    std::shared_ptr<MediaAvGenerationPurgeTarget>
    generationPurgeTarget() const noexcept;

    ::media::Status bindResource(MediaGraphExecutionContext& context,
                                 const MediaBufferRef& buffer) override;
    ::media::Status bindStreamConfig(MediaGraphExecutionContext& context,
                                     const MediaBufferRef& buffer) override;
    ::media::Status write(MediaGraphExecutionContext& context,
                          const MediaBufferRef& buffer) override;
    ::media::Result<MediaMuxSessionPollResult> poll(
        MediaGraphExecutionContext& context, const MediaChannel* packetInput) override;
    bool hasPendingOutput() const noexcept override;
    bool bindingsReady() const noexcept override;
    ::media::Status flush(MediaGraphExecutionContext& context) override;
    ::media::Status finish(MediaGraphExecutionContext& context,
        MediaMuxCompletionIntent intent) override;
    void abort() noexcept override;

private:
    using State = ProjectMpegTsGenerationSessionState::State;
    using TimelineState =
        ProjectMpegTsGenerationSessionState::TimelineState;
    ::media::Result<MediaMuxSessionPollResult> pollInternal(
        MediaGraphExecutionContext& context, bool consumeOutput, const MediaChannel* packetInput);
    ::media::Status bindRuntimePlan(MediaGraphExecutionContext& context,
                                    const MediaBufferRef& buffer);
    ::media::Status bindSink(const MediaBufferRef& buffer);
    ::media::Status tryActivate(MediaGraphExecutionContext& context);
    ::media::Status validateAccessUnitLocked(
        const MediaBufferRef& buffer) const;
    ::media::Status fail(::media::ErrorInfo error);
    ::media::Status terminalStatus() const;
    ::media::Status closeOwnedResources() noexcept;

    std::shared_ptr<MediaProtocolOutputGenerationState> m_generationState;
    std::shared_ptr<ProjectMpegTsGenerationSessionState> m_generationSession;
    std::shared_ptr<MediaProtocolOutputRuntimeAuthority> m_outputAuthority;
    std::shared_ptr<MediaNodeWakeup> m_producerWakeup;
    std::optional<MediaProtocolOutputSessionKey>& m_plannedSession;
    std::optional<MediaTranscodeStreamSet>& m_streamSet;
    State& m_state;
    std::shared_ptr<const MediaProjectMpegTsRuntimeOutputPlan>&
        m_outputPlan;
    std::optional<MediaProtocolOutputActivation>& m_activation;
    std::unique_ptr<MediaTsMuxSession>& m_session;
    std::optional<MediaRunningTime>& m_nextTransportDeadline;
    std::optional<MediaRunningTime>& m_latestAcceptedEmission;
    TimelineState& m_timelineState;
    std::atomic<std::uint64_t>& m_generation;
    std::optional<MediaTsProgramClockOrigin> m_programOrigin;
    std::unique_ptr<MediaOutputByteSink> m_sink;
    MediaBufferRef m_videoConfig;
    MediaBufferRef m_audioConfig;
    std::optional<::media::ErrorInfo> m_failure;
    bool m_resourcesClosed = false;
};

} // namespace media::ffmpeg::graph
