#include "internal/graph/planner/realtime/MediaPreparedRealtimeInput.h"

#include <algorithm>
#include <utility>

namespace media::ffmpeg::graph {

MediaPreparedRealtimeInput::MediaPreparedRealtimeInput(
    std::unique_ptr<FFmpegFormatContextBuffer> buffer)
    : m_genericBuffer(std::move(buffer))
{
}

MediaPreparedRealtimeInput::MediaPreparedRealtimeInput(
    std::unique_ptr<MediaPreparedGenericInputBuffer> buffer)
    : m_preparedGenericBuffer(std::move(buffer))
{
}

MediaPreparedRealtimeInput::MediaPreparedRealtimeInput(
    std::unique_ptr<MediaTsPreparedInputBuffer> buffer)
    : m_tsBuffer(std::move(buffer))
{
}

MediaPreparedRealtimeInput::MediaPreparedRealtimeInput(
    std::shared_ptr<MediaRawRtpPreparedInputBuffer> buffer)
    : m_rawRtpBuffer(std::move(buffer))
{
}

::media::Result<MediaPreparedRealtimeInput> MediaPreparedRealtimeInput::create(
    ::media::ffmpeg::InputFormatContextPtr context)
{
    auto buffer = FFmpegFormatContextBuffer::createInput(std::move(context));
    if (!buffer) {
        return ::media::Result<MediaPreparedRealtimeInput>::failure(buffer.error());
    }
    return ::media::Result<MediaPreparedRealtimeInput>::success(
        MediaPreparedRealtimeInput(std::move(buffer).value()));
}

::media::Result<MediaPreparedRealtimeInput> MediaPreparedRealtimeInput::create(
    MediaPreparedGenericInput input)
{
    auto buffer = std::make_unique<MediaPreparedGenericInputBuffer>(
        std::move(input));
    return ::media::Result<MediaPreparedRealtimeInput>::success(
        MediaPreparedRealtimeInput(std::move(buffer)));
}

::media::Result<MediaPreparedRealtimeInput>
MediaPreparedRealtimeInput::createMpegTs(
    std::unique_ptr<MediaTsInputSession> preflightSession,
    MediaTsRuntimeSessionFactory runtimeSessionFactory)
{
    auto buffer = MediaTsPreparedInputBuffer::create(
        std::move(preflightSession), std::move(runtimeSessionFactory));
    if (!buffer) {
        return ::media::Result<MediaPreparedRealtimeInput>::failure(buffer.error());
    }
    return ::media::Result<MediaPreparedRealtimeInput>::success(
        MediaPreparedRealtimeInput(std::move(buffer).value()));
}

::media::Result<MediaPreparedRealtimeInput>
MediaPreparedRealtimeInput::createRawRtp(MediaPreparedRawRtpInput prepared)
{
    auto buffer = MediaRawRtpPreparedInputBuffer::create(std::move(prepared));
    if (!buffer) {
        return ::media::Result<MediaPreparedRealtimeInput>::failure(
            buffer.error());
    }
    return ::media::Result<MediaPreparedRealtimeInput>::success(
        MediaPreparedRealtimeInput(std::move(buffer).value()));
}

::media::Result<MediaPreparedRealtimeInput> MediaPreparedRealtimeInput::openCapture(const std::string& deviceId, int outputWidth, int outputHeight)
{
    using Prepared = ::media::Result<MediaPreparedRealtimeInput>;
    auto input = MediaCaptureInput::open(deviceId);
    if (!input) return Prepared::failure(input.error());
    const auto& facts = input.value()->facts();
    if (input.value()->offersIndependentHardwareFrames() &&
        (!outputWidth || outputWidth == facts.width) && (!outputHeight || outputHeight == facts.height)) {
        auto ready = input.value()->prepareIndependentHardwareFrames();
        if (!ready) return Prepared::failure(ready.error());
        if (!facts.hardwareSurfaceFormat)
            return Prepared::failure(ErrorInfo::notInitialized("prepared capture lacks hardware surface layout"));
    }
    MediaPreparedRealtimeInput prepared;
    prepared.m_captureBuffer = std::make_unique<MediaPreparedCaptureBuffer>(std::move(input.value()));
    return Prepared::success(std::move(prepared));
}

const MediaCaptureInputFacts* MediaPreparedRealtimeInput::captureFacts() const noexcept
{
    return m_captureBuffer ? m_captureBuffer->facts() : nullptr;
}

bool MediaPreparedRealtimeInput::valid() const noexcept
{
    return captureFacts() || (m_genericBuffer && m_genericBuffer->context() &&
            m_genericBuffer->inputSnapshotComplete()) ||
           (m_preparedGenericBuffer &&
            m_preparedGenericBuffer->inputSnapshotComplete()) || m_tsBuffer ||
           m_rawRtpBuffer;
}

const MediaPreparedGenericInputPlan*
MediaPreparedRealtimeInput::genericPlan() const noexcept
{
    return m_preparedGenericBuffer ? &m_preparedGenericBuffer->plan() : nullptr;
}

const MediaPreparedGenericInputEvidence*
MediaPreparedRealtimeInput::genericEvidence() const noexcept
{
    return m_preparedGenericBuffer ? &m_preparedGenericBuffer->evidence() : nullptr;
}

const MediaAvSyncStartupPolicy*
MediaPreparedRealtimeInput::genericStartup() const noexcept
{
    return m_preparedGenericBuffer ? &m_preparedGenericBuffer->startup() : nullptr;
}

std::optional<MediaPreparedRealtimeInputKind> MediaPreparedRealtimeInput::kind() const noexcept
{
    if (m_captureBuffer) return MediaPreparedRealtimeInputKind::Capture;
    if (m_genericBuffer || m_preparedGenericBuffer) return MediaPreparedRealtimeInputKind::Generic;
    if (m_tsBuffer) return MediaPreparedRealtimeInputKind::MpegTs;
    if (m_rawRtpBuffer) return MediaPreparedRealtimeInputKind::RawRtp;
    return std::nullopt;
}

const FFmpegInputStreamSnapshot* MediaPreparedRealtimeInput::inputStreamSnapshot(int streamIndex) const noexcept
{
    if (m_genericBuffer) return m_genericBuffer->inputStreamSnapshot(streamIndex);
    if (m_preparedGenericBuffer) return m_preparedGenericBuffer->inputStreamSnapshot(streamIndex);
    if (m_rawRtpBuffer) return nullptr;
    if (!m_tsBuffer) return nullptr;
    const auto& snapshots = m_tsBuffer->streamSnapshots();
    const auto found = std::find_if(snapshots.begin(), snapshots.end(),
        [streamIndex](const FFmpegInputStreamSnapshot& snapshot) {
            return snapshot.index == streamIndex;
        });
    return found == snapshots.end() ? nullptr : &*found;
}

::media::Status MediaPreparedRealtimeInput::startRawRtpPreflightCapture()
{
    if (!m_rawRtpBuffer) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "raw RTP preflight capture requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->startPreflightCapture();
}

::media::Result<MediaRawRtpProbeLease>
MediaPreparedRealtimeInput::acquireRawRtpProbeLease() const
{
    if (!m_rawRtpBuffer) {
        return ::media::Result<MediaRawRtpProbeLease>::failure(
            ::media::ErrorInfo::invalidArgument(
                "raw RTP probe requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->acquireProbeLease(m_rawRtpBuffer);
}

::media::Status MediaPreparedRealtimeInput::waitForRawRtpProbeData(
    std::uint64_t previousIngressFrontier,
    std::chrono::steady_clock::time_point deadline,
    std::stop_token stopToken)
{
    if (!m_rawRtpBuffer) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "raw RTP probe wait requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->waitForProbeData(
        previousIngressFrontier, deadline, stopToken);
}

::media::Status MediaPreparedRealtimeInput::rawRtpCaptureStatus()
{
    if (!m_rawRtpBuffer) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "raw RTP capture status requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->captureStatus();
}

::media::Result<MediaRtpIngressObservation>
MediaPreparedRealtimeInput::rawRtpIngressObservation()
{
    if (!m_rawRtpBuffer) {
        return ::media::Result<MediaRtpIngressObservation>::failure(
            ::media::ErrorInfo::invalidArgument(
                "raw RTP ingress observation requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->ingressObservation();
}

::media::Result<MediaPreparedRtpIngressSnapshot>
MediaPreparedRealtimeInput::rawRtpIngressSnapshot(
    const std::optional<MediaRtpIngressSnapshotWait>& wait) const
{
    if (!m_rawRtpBuffer) return ::media::Result<MediaPreparedRtpIngressSnapshot>::failure(
        ::media::ErrorInfo::invalidArgument("RTP ingress snapshot requires a prepared raw RTP input"));
    return m_rawRtpBuffer->ingressSnapshot(m_rawRtpBuffer, wait);
}

::media::Result<std::size_t>
MediaPreparedRealtimeInput::rawRtpPreparedByteCapacity() const
{
    if (!m_rawRtpBuffer) {
        return ::media::Result<std::size_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "raw RTP prepared byte capacity requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->preparedByteCapacity();
}

::media::Result<std::size_t>
MediaPreparedRealtimeInput::rawRtpMaximumDatagramBytes() const
{
    if (!m_rawRtpBuffer) {
        return ::media::Result<std::size_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "raw RTP datagram capacity requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->maximumDatagramBytes();
}

::media::Result<MediaPreparedRtpStorageReservation>
MediaPreparedRealtimeInput::rawRtpPreparationStorage() const
{
    if (!m_rawRtpBuffer)
        return ::media::Result<MediaPreparedRtpStorageReservation>::failure(
            ::media::ErrorInfo::invalidArgument("Prepared RTP storage requires a raw RTP input"));
    return m_rawRtpBuffer->preparationStorage();
}

::media::Result<std::uint64_t>
MediaPreparedRealtimeInput::rawRtpReplayAccessUnitBound() const
{
    if (!m_rawRtpBuffer) {
        return ::media::Result<std::uint64_t>::failure(
            ::media::ErrorInfo::notInitialized(
                "RTP replay retention requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->sealedReplayAccessUnitBound();
}

::media::Status MediaPreparedRealtimeInput::configureRawRtpRuntimeIngress(
    const MediaRtpIngressPlan& plan)
{
    if (!m_rawRtpBuffer) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "raw RTP runtime ingress requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->configureRuntimeIngress(plan);
}

::media::Status MediaPreparedRealtimeInput::finishRawRtpPreflightCapture()
{
    if (!m_rawRtpBuffer) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "raw RTP preflight capture completion requires a prepared raw RTP input"));
    }
    return m_rawRtpBuffer->finishPreflightCapture();
}

::media::Result<MediaBufferRef> MediaPreparedRealtimeInput::releaseBuffer()
{
    if (m_captureBuffer) return ::media::Result<MediaBufferRef>::success(MediaBufferRef(std::move(m_captureBuffer)));
    if (m_genericBuffer) return ::media::Result<MediaBufferRef>::success(MediaBufferRef(m_genericBuffer.release()));
    if (m_preparedGenericBuffer) {
        return ::media::Result<MediaBufferRef>::success(
            MediaBufferRef(m_preparedGenericBuffer.release()));
    }
    if (m_tsBuffer) {
        if (auto materialized = m_tsBuffer->materializeSession(); !materialized) {
            return ::media::Result<MediaBufferRef>::failure(materialized.error());
        }
        return ::media::Result<MediaBufferRef>::success(
            MediaBufferRef(m_tsBuffer.release()));
    }
    if (m_rawRtpBuffer) {
        return ::media::Result<MediaBufferRef>::success(
            std::move(m_rawRtpBuffer));
    }
    return ::media::Result<MediaBufferRef>::failure(
        ::media::ErrorInfo::notInitialized("prepared realtime input was already transferred"));
}

} // namespace media::ffmpeg::graph
