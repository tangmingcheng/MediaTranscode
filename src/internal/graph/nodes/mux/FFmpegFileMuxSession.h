#pragma once

#include "internal/graph/nodes/mux/MediaMuxSession.h"
#include "internal/graph/nodes/mux/FFmpegRtspRecovery.h"
#include "internal/graph/model/MediaGraphTypes.h"
#include "internal/graph/model/MediaStreamKind.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"

#include <optional>
#include <vector>

struct AVFormatContext;

namespace media::ffmpeg::graph {

class FFmpegFileMuxSession final : public MediaMuxSession {
public:
    FFmpegFileMuxSession(bool expectVideo, bool expectAudio,
                         std::optional<RtspRecoveryOptions> recovery) noexcept;
    ~FFmpegFileMuxSession() override;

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
    ::media::Status validatePlannedStream(MediaStreamKind kind) const;
    ::media::Status registerPendingStreamConfigs();
    ::media::Status registerStreamFromConfig(const MediaBufferRef& buffer);
    ::media::Status registerStreamFromCodecContext(const MediaBufferRef& buffer);
    ::media::Status registerStreamFromCodecParameters(const MediaBufferRef& buffer);
    ::media::Status writeHeaderIfReady();
    ::media::Status writePacketNow(const MediaBufferRef& buffer);
    ::media::Status writeTrailerIfNeeded();
    ::media::Status preserve(::media::Status status);
    ::media::Status terminalStatus() const;
    bool expectedStreamsRegistered() const noexcept;
    void release() noexcept;

    ::media::ffmpeg::OutputFormatContextPtr m_outputContextOwner;
    AVFormatContext* m_outputContext = nullptr;
    std::optional<FFmpegRtspRecovery> m_recovery;
    bool m_ioExpired = false;
    ::media::Status handleDeliveryError(::media::Status status);
    bool m_expectVideo = false;
    bool m_expectAudio = false;
    std::atomic_bool m_ioInterrupted{false};
    bool m_headerWritten = false;
    bool m_trailerAttempted = false;
    int finalizeMuxer() noexcept;
    bool m_finished = false;
    bool m_preparationCancelled = false;
    int m_videoStreamIndex = invalidMediaStreamIndex;
    int m_audioStreamIndex = invalidMediaStreamIndex;
    std::vector<MediaBufferRef> m_pendingStreamConfigs;
    std::optional<::media::ErrorInfo> m_terminalFailure;
};

} // namespace media::ffmpeg::graph
