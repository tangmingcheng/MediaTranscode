#pragma once

#include "internal/graph/nodes/FFmpegCodecNodeRuntime.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoEncoderCodecApi.h"
#include "internal/graph/runtime/lifecycle/MediaInputTerminalTracker.h"
#include "internal/graph/sync/lineage/MediaVideoLineageState.h"
#include "internal/graph/model/MediaHardwareDescriptor.h"
#include "internal/graph/model/MediaVideoExecutionContract.h"
#include "internal/graph/nodes/video/MediaVideoEncodedProgressState.h"

#include "internal/graph/diagnostics/MediaVideoEncoderExecutionObservation.h"
#include "internal/graph/builder/codec/CodecResolverEncoderContextBuilder.h"
#include "internal/graph/planner/capability/MediaVideoEncoderReadback.h"

#include <atomic>
#include <set>
#include <string_view>
#include <optional>
#include <deque>

namespace media::ffmpeg::graph {

class MediaGraphPayloadCreditLease;

class VideoEncodeLineageState final : public MediaVideoLineageState {
public:
    VideoEncodeLineageState(
        std::shared_ptr<MediaCodecLineageRegistry> registry,
        std::shared_ptr<MediaVideoEncoderCodecApi> codecApi) noexcept;

    MediaInputTerminalTracker terminals { { "frame" } };
    bool eofEmitted = false;
    bool receivePending = false;
    bool flushPending = false;
    bool flushIsEof = false;
    bool flushSent = false;
    MediaBufferRef flushBuffer;
    ::media::ffmpeg::FramePtr pendingFrame;
    std::shared_ptr<MediaGraphPayloadCreditLease> pendingPayloadCredit;
    std::shared_ptr<const MediaCanonicalLineage> pendingLineage;
    std::optional<MediaVideoPresentationProgress> pendingPresentationProgress;
    MediaEncoderInputObservation pendingInputObservation;
    MediaVideoEncodedProgressState encodedProgress;
    std::set<std::uint64_t> lineageGenerations;
    AVBufferRef* pendingSubmissionLineage = nullptr;
    std::deque<AVBufferRef*> submissionOrderLineage;
    bool generationStartPending = true;
    bool firstGenerationPacketPending = true;
    bool codecResetPending = false;
    bool codecUsedSinceReset = false;

    void bindCodec(MediaBufferRef owner, AVCodecContext* context) noexcept;
    void resetCodecBinding() noexcept;
    void resetForLifecycle() noexcept;

protected:
    void clearOwnedLineage(const MediaAvGenerationPurge& purge) noexcept override;

private:
    void clearLineageStorage() noexcept;
    std::shared_ptr<MediaVideoEncoderCodecApi> m_codecApi;
    MediaBufferRef m_codecOwner;
    AVCodecContext* m_codecContext = nullptr;
};

class VideoEncodeNode final : public FFmpegCodecNodeRuntime {
public:
    explicit VideoEncodeNode(MediaNodeId nodeId);
    VideoEncodeNode(
        MediaNodeId nodeId,
        std::shared_ptr<MediaCodecLineageRegistry> lineageRegistry);
    VideoEncodeNode(
        MediaNodeId nodeId,
        std::shared_ptr<MediaCodecLineageRegistry> lineageRegistry,
        std::shared_ptr<MediaVideoEncoderCodecApi> codecApi);
    static MediaNodeKind staticKind() noexcept;
    void bindRecoveryRequest(std::shared_ptr<std::atomic_bool> request) noexcept
    {
        m_recoveryRequest = std::move(request);
    }
    static std::string_view generationPurgeIdentity() noexcept;
    std::shared_ptr<MediaAvGenerationPurgeTarget>
    generationPurgeTarget() const noexcept;
    ::media::Status start(MediaGraphExecutionContext& context) override;
    void abort(MediaGraphExecutionContext& context) noexcept override;

protected:
    ::media::Result<MediaNodeProcessResult> onProcess(MediaGraphExecutionContext& context) override;
    bool pendingOutputIsCurrent(const MediaBufferRef& buffer) const noexcept override;
    ::media::Status stop(MediaGraphExecutionContext& context) override;

private:
    ::media::Result<bool> receivePackets(MediaGraphExecutionContext& context);
    ::media::Result<MediaNodeProcessResult> submitPendingFrame(
        MediaGraphExecutionContext& context);
    ::media::Result<MediaNodeProcessResult> continueFlush(MediaGraphExecutionContext& context);
    ::media::Status drainEncoderForStop();
    void resetRuntimeState() noexcept;
    ::media::Status attachPendingLineage();
    ::media::Status reopenEncoder();
    ::media::Status resetEncoder();

private:
    std::shared_ptr<std::atomic_bool> m_recoveryRequest;
    bool m_firstFrameDiagnosticEmitted = false;
    bool m_firstSubmitDiagnosticEmitted = false;
    bool m_firstPacketDiagnosticEmitted = false;
    bool m_firstPacketFootprintDiagnosticEmitted = false;
    MediaVideoEncoderExecutionObservation m_executionObservation;
    std::optional<bool> m_sendWouldBlock;
    std::optional<bool> m_forceGenerationStartKeyFrame;
    std::optional<bool> m_copyOpaqueLineage;
    MediaVideoEncoderAbortPolicy m_abortPolicy =
        MediaVideoEncoderAbortPolicy::Unknown;
    std::shared_ptr<MediaCodecLineageRegistry> m_lineageRegistry;
    std::shared_ptr<MediaVideoEncoderCodecApi> m_codecApi;
    std::shared_ptr<VideoEncodeLineageState> m_lineageState;
    std::optional<MediaHardwareDescriptor> m_inputContract;
    std::uint64_t m_drmPrimeFrames = 0;
    std::uint64_t m_softwareFrames = 0;
    std::shared_ptr<const CodecResolverEncoderReopenRecipe> m_reopenRecipe;
    std::shared_ptr<const void> m_preparationStorageOwner;
    std::optional<MediaVideoEncoderReadback> m_openedReadback;
    std::optional<MediaVideoEncoderCompletionContract> m_preparedCompletion;
};

} // namespace media::ffmpeg::graph
