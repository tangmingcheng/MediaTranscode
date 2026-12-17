#include "internal/graph/nodes/audio/AudioEncodeNode.h"
#include "internal/graph/nodes/audio/AudioCodecResolverNode.h"

#include <cstring>

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/ffmpeg/FFmpegBufferFactory.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/runtime/ffmpeg/FFmpegCodecParametersMaterializer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/runtime/buffer/MediaBoundCanonicalAudioBuffer.h"
#include "internal/graph/runtime/buffer/MediaEncodedAudioLineageBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegCodecContextBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegCodecParametersBuffer.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/sync/MediaCanonicalAudioSamplesBuffer.h"
#include "internal/graph/sync/lineage/MediaAudioLineageIdentities.h"
#include "internal/graph/sync/lineage/MediaAudioLineageCapacity.h"

extern "C" {
#include <libavutil/error.h>
}

#include "internal/graph/time/MediaSteadyClock.h"

#include <algorithm>
#include <utility>

namespace media::ffmpeg::graph {

AudioEncodeLineageState::AudioEncodeLineageState(
    MediaAudioLineageExecutionMode mode,
    std::size_t capacity,
    std::optional<MediaAudioEncoderFifoRetentionPlan> retention) noexcept
    : MediaAudioLineageState(
          mode == MediaAudioLineageExecutionMode::SynchronizedReleasedAudio,
          capacity)
    , frameQueue(mode, capacity, std::move(retention))
{
}

void AudioEncodeLineageState::clearOwnedLineage(
    const MediaAvGenerationPurge&) noexcept
{
    if (activeOrigin && m_codecContext) needsFreshEncoder = true;
    if (!needsFreshEncoder && m_codecApi && m_codecContext) {
        m_codecApi->flushBuffers(m_codecContext);
    }
    clearLineageStorage(false);
}

void AudioEncodeLineageState::clearLineageStorage(
    bool resetFrameQueue) noexcept
{
    startup = {};
    receivePending = false;
    if (resetFrameQueue) {
        frameQueue.reset();
    } else {
        frameQueue.clearQueuedSamples();
    }
    pendingFrame.reset();
    pendingFragments.clear();
    submittedLineage.reset();
    activeOrigin.reset();
    flushPending = false;
    flushIsEof = false;
    flushSent = false;
    flushBuffer.reset();
    terminals.reset();
    eofEmitted = false;
}

void AudioEncodeLineageState::resetForLifecycle() noexcept
{
    needsFreshEncoder = false;
    clearLineageStorage(true);
    resetLifecycleLineage();
    resetCodecBinding();
}

::media::Status AudioEncodeLineageState::preflightIncomingLineage(
    std::span<const MediaAudioIntervalFragment> incoming) const
{
    MediaAudioLineageCapacity leases(capacity());
    if (auto status = frameQueue.observeLineageCapacity(leases); !status) {
        return status;
    }
    if (!pendingFragments.empty()) {
        if (auto status = leases.observe(pendingFragments); !status) {
            return status;
        }
    }
    if (auto status = submittedLineage.observeLineageCapacity(leases); !status) {
        return status;
    }
    return leases.observe(incoming);
}

void AudioEncodeLineageState::setCodecApi(
    std::shared_ptr<AudioEncoderCodecApi> codecApi) noexcept
{
    m_codecApi = std::move(codecApi);
}

void AudioEncodeLineageState::bindCodec(
    MediaBufferRef owner, AVCodecContext* context) noexcept
{
    m_codecOwner = std::move(owner);
    m_codecContext = context;
}

void AudioEncodeLineageState::resetCodecBinding() noexcept
{
    m_codecContext = nullptr;
    m_codecOwner.reset();
}

AudioEncodeNode::AudioEncodeNode(
    MediaNodeId nodeId,
    MediaAudioLineageExecutionMode lineageMode,
    std::shared_ptr<AudioEncodeLineageState> lineageState)
    : AudioEncodeNode(nodeId, lineageMode, std::move(lineageState),
                      makeFFmpegAudioEncoderCodecApi())
{
}

AudioEncodeNode::AudioEncodeNode(
    MediaNodeId nodeId,
    MediaAudioLineageExecutionMode lineageMode,
    std::shared_ptr<AudioEncodeLineageState> lineageState,
    std::shared_ptr<AudioEncoderCodecApi> codecApi)
    : FFmpegCodecNodeRuntime(nodeId, staticKind(), "AudioEncodeNode")
    , m_lineageState(std::move(lineageState))
    , m_receivePending(m_lineageState->receivePending)
    , m_flushPending(m_lineageState->flushPending)
    , m_flushIsEof(m_lineageState->flushIsEof)
    , m_flushSent(m_lineageState->flushSent)
    , m_flushBuffer(m_lineageState->flushBuffer)
    , m_codecApi(std::move(codecApi))
    , m_frameQueue(m_lineageState->frameQueue)
    , m_pendingFrame(m_lineageState->pendingFrame)
    , m_pendingFragments(m_lineageState->pendingFragments)
    , m_submittedLineage(m_lineageState->submittedLineage)
    , m_lineageMode(lineageMode)
    , m_activeOrigin(m_lineageState->activeOrigin)
{
    m_lineageState->setCodecApi(m_codecApi);
}

MediaNodeKind AudioEncodeNode::staticKind() noexcept
{
    return MediaNodeKind::AudioEncode;
}

std::string_view AudioEncodeNode::generationPurgeIdentity() noexcept
{
    return MediaAudioEncodeLineageIdentity;
}

std::shared_ptr<MediaAvGenerationPurgeTarget>
AudioEncodeNode::generationPurgeTarget() const noexcept
{
    return m_lineageState->synchronized() ? m_lineageState : nullptr;
}

bool AudioEncodeNode::pendingOutputIsCurrent(const MediaBufferRef& buffer) const noexcept
{
    if (dynamic_cast<const FFmpegCodecContextBuffer*>(buffer.get()) ||
        dynamic_cast<const FFmpegCodecParametersBuffer*>(buffer.get())) {
        return true;
    }
    const auto* encoded = dynamic_cast<const MediaEncodedAudioLineageBuffer*>(buffer.get());
    return m_lineageState && m_lineageState->pendingOutputIsCurrent(
        buffer, encoded ? std::optional<std::uint64_t>(
                              encoded->audioOrigin().generation)
                        : std::nullopt);
}

::media::Status AudioEncodeNode::start(MediaGraphExecutionContext& context) { resetRuntimeState(); return FFmpegCodecNodeRuntime::start(context); }
::media::Status AudioEncodeNode::stop(MediaGraphExecutionContext& context) { logStageObservations(); auto status = FFmpegCodecNodeRuntime::stop(context); resetRuntimeState(); return status; }
void AudioEncodeNode::abort(MediaGraphExecutionContext& context) noexcept { logStageObservations(); FFmpegCodecNodeRuntime::abort(context); resetRuntimeState(); }

void AudioEncodeNode::logStageObservations() const noexcept
{
    m_inputObservation.log(nodeId().value, "encoder_input");
    m_submitObservation.log(nodeId().value, "encoder_submitted");
    m_packetObservation.log(nodeId().value, "encoder_packet");
    m_commitObservation.log(nodeId().value, "encoder_committed");
}

::media::Status AudioEncodeNode::commitReservedOutput(const MediaBufferRef& buffer)
{
    auto status = FFmpegCodecNodeRuntime::commitReservedOutput(buffer);
    if (!status) return status;
    if (const auto* encoded = dynamic_cast<const MediaEncodedAudioLineageBuffer*>(buffer.get())) {
        const auto fragments = encoded->fragments();
        m_commitObservation.observe(encoded->audioOrigin().generation,
            {fragments.front().interval.begin, fragments.back().interval.end,
             encoded->audioOrigin().outputSampleRate});
    }
    return status;
}
void AudioEncodeNode::resetRuntimeState() noexcept
{
    auto lineageLock = m_lineageState->lock();
    m_queuedFrameBeforeCodecTraced = false;
    m_codecBoundTraced = false;
    m_firstFrameTraced = false;
    m_inputObservation = {};
    m_submitObservation = {};
    m_packetObservation = {};
    m_commitObservation = {};
    m_lineageState->resetForLifecycle();
}

::media::Result<MediaNodeProcessResult> AudioEncodeNode::onProcess(MediaGraphExecutionContext& context)
{
    if (hasCodecContext() && !codecMetadataPublished())
        return processProgress(publishCodecMetadata(context));
    auto lineageLock = m_lineageState->lock();
    if (m_flushPending) return continueFlush(context);
    if (m_receivePending) {
        auto receiveResult = receivePackets(context);
        if (!receiveResult) return processProgress(::media::Status::failure(receiveResult.error()));
        m_receivePending = false;
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
    }
    if (m_pendingFrame || m_frameQueue.hasFullFrame()) {
        return encodeQueuedFrame(context, false);
    }
    if (m_lineageState->terminals.finished()) {
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
    }

    if (!hasCodecContext()) {
        auto* frameInput = context.findInputChannel(nodeId(), "frame");
        if (!m_queuedFrameBeforeCodecTraced && frameInput &&
            frameInput->size() != 0) {
            m_queuedFrameBeforeCodecTraced = true;
            mediaGraphDiagnosticLog(
                MediaGraphDiagnosticLevel::State,
                MediaGraphDiagnosticPhase::RuntimeNode,
                std::string("audio_encode_trace stage=frame_waiting_for_codec queued=") +
                    std::to_string(frameInput->size()));
        }
        auto codecInput = tryPopInputOptional(context, "codec");
        if (!codecInput) {
            return ::media::Result<MediaNodeProcessResult>::failure(codecInput.error());
        }
        if (!codecInput.value()) {
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::waiting());
        }
        if (!tryBindCodecContext(*codecInput.value())) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument("AudioEncodeNode expected codec context on codec input"));
        }
        m_lineageState->bindCodec(*codecInput.value(), codecContext());
        if (!m_codecBoundTraced) {
            m_codecBoundTraced = true;
            mediaGraphDiagnosticLog(
                MediaGraphDiagnosticLevel::State,
                MediaGraphDiagnosticPhase::RuntimeNode,
                "audio_encode_trace stage=codec_bound");
        }
        if (m_lineageMode == MediaAudioLineageExecutionMode::SynchronizedReleasedAudio ||
            codecContext()->frame_size > 0) {
            auto queueStatus = m_frameQueue.configure(*codecContext());
            if (!queueStatus) {
                return ::media::Result<MediaNodeProcessResult>::failure(queueStatus.error());
            }
        }
        auto emitStatus = publishCodecMetadata(context);
        if (!emitStatus) {
            return processProgress(std::move(emitStatus));
        }
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
    }

    auto input = tryPopFirstInputOptional(context);
    if (!input) {
        return ::media::Result<MediaNodeProcessResult>::failure(input.error());
    }
    if (!input.value()) {
        MediaChannel* frameInput = context.findInputChannel(nodeId(), "frame");
        if (frameInput && frameInput->drained()) {
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                "audio_encode_trace stage=frame_channel_closed node=" + std::to_string(nodeId().value));
            m_lineageState->terminals.markClosed("frame");
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
        }
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::waiting());
    }

    const MediaBufferRef& buffer = *input.value();
    if (tryBindCodecContext(buffer)) {
        m_lineageState->bindCodec(buffer, codecContext());
        auto emitStatus = publishCodecMetadata(context);
        if (!emitStatus) {
            return processProgress(std::move(emitStatus));
        }
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
    }

    const auto endGeneration = mediaEndGeneration(buffer);
    if (!endGeneration) return processProgress(::media::Status::failure(endGeneration.error()));
    if (endGeneration.value()) {
        if (!m_lineageState->synchronized())
            return processProgress(::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "EndGeneration requires synchronized audio encoder lineage")));
        if (auto status = m_lineageState->observe(*endGeneration.value()); !status)
            return processProgress(std::move(status));
        if (auto status = m_lineageState->authorizeRetainedControl(buffer); !status)
            return processProgress(std::move(status));
        if (!m_activeOrigin) {
            if (m_pendingFrame || m_receivePending || m_frameQueue.queuedSamples() || !m_pendingFragments.empty())
                return processProgress(::media::Status::failure(::media::ErrorInfo::internalError(
                    "Audio encoder without a playback origin has pending media")));
            if (auto status = m_submittedLineage.finish(); !status) return processProgress(std::move(status));
            if (auto status = m_frameQueue.finishLineage(); !status) return processProgress(std::move(status));
            return processProgress(emitOutput(context, "packet", buffer));
        }
    }
    if (buffer->isEof() || buffer->isFlush() || endGeneration.value()) {
        const bool eof = buffer->isEof();
        if (eof && m_lineageState->eofEmitted) {
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
        }
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
            "audio_encode_trace stage=terminal_received node=" + std::to_string(nodeId().value) +
            " kind=" + (eof ? "eof" : buffer->isFlush() ? "flush" : "end_generation"));
        m_flushPending = true;
        m_flushIsEof = eof;
        m_flushSent = false;
        m_flushBuffer = buffer;
        return continueFlush(context);
    }

    MediaBufferRef media = buffer;
    if (!m_firstFrameTraced) {
        m_firstFrameTraced = true;
        mediaGraphDiagnosticLog(
            MediaGraphDiagnosticLevel::State,
            MediaGraphDiagnosticPhase::RuntimeNode,
            "audio_encode_trace stage=first_frame");
    }
    std::span<const MediaAudioIntervalFragment> fragments;
    std::optional<MediaAudioPlaybackOrigin> incomingOrigin;
    const auto* bound = dynamic_cast<const MediaBoundCanonicalAudioBuffer*>(buffer.get());
    if (m_lineageMode == MediaAudioLineageExecutionMode::SynchronizedReleasedAudio) {
        if (!bound) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Synchronized AudioEncodeNode requires bound canonical audio"));
        }
        if (!m_lineageState) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::notInitialized(
                    "Synchronized AudioEncodeNode requires planned lineage state"));
        }
        auto disposition = m_lineageState->classifyObservation(
            bound->audioOrigin().generation);
        if (!disposition)
            return ::media::Result<MediaNodeProcessResult>::failure(disposition.error());
        if (disposition.value() == MediaAudioLineageGenerationDisposition::DropStale)
            return processProgress();
        if (m_activeOrigin && *m_activeOrigin != bound->audioOrigin()) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "AudioEncodeNode rejects changed active playback origin"));
        }
        if (m_lineageState->needsFreshEncoder) {
            auto status = reopenEncoder(context);
            if (!status) return processProgress(std::move(status));
        }
        incomingOrigin = bound->audioOrigin();
        m_inputObservation.observe(incomingOrigin->generation, bound->media()->interval());
        media = bound->media()->media();
        fragments = bound->media()->fragments();
        if (auto status = m_lineageState->preflightIncomingLineage(
                fragments); !status) {
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
        }
    } else if (bound) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Legacy AudioEncodeNode rejects bound canonical audio"));
    }
    AVFrame* frame = FFmpegFrameView::writableFrame(media);
    if (!frame) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument("AudioEncodeNode expected frame buffer"));
    }

    ::media::ffmpeg::FramePtr pendingFrame;
    if (!m_frameQueue.configured()) {
        pendingFrame.reset(av_frame_clone(frame));
        if (!pendingFrame) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::allocationFailed(
                    "AudioEncodeNode failed to retain an exact pending frame"));
        }
    }
    if (incomingOrigin) {
        if (auto status = m_lineageState->observe(incomingOrigin->generation); !status) {
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
        }
        if (!m_activeOrigin) {
            m_activeOrigin = *incomingOrigin;
        }
    }

    if (m_frameQueue.configured()) {
        auto queueStatus = m_frameQueue.push(*frame, fragments);
        if (!queueStatus) {
            return ::media::Result<MediaNodeProcessResult>::failure(queueStatus.error());
        }
        if (!m_frameQueue.hasFullFrame()) {
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
        }
        return encodeQueuedFrame(context, false);
    }

    if (!m_codecApi) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::notInitialized("AudioEncodeNode requires an encoder codec API"));
    }
    m_pendingFrame = std::move(pendingFrame);
    m_pendingFragments.assign(fragments.begin(), fragments.end());
    return encodeQueuedFrame(context, false);
}

::media::Result<MediaNodeProcessResult> AudioEncodeNode::encodeQueuedFrame(
    MediaGraphExecutionContext& context,
    bool allowPartial)
{
    if (!m_pendingFrame) {
        auto frame = m_frameQueue.hasFullFrame()
            ? m_frameQueue.popFullFrame()
            : (allowPartial ? m_frameQueue.popRemainingFrame()
                            : ::media::Result<AudioEncoderFrameQueue::QueuedFrame>::failure(
                                  ::media::ErrorInfo::wouldBlock("AudioEncodeNode has no complete queued frame")));
        if (!frame) {
            return ::media::Result<MediaNodeProcessResult>::failure(frame.error());
        }
        auto queued = std::move(frame).value();
        m_pendingFrame = std::move(queued.media);
        m_pendingFragments = std::move(queued.fragments);
    }

    std::optional<AudioEncoderPacketLineageMapper::PreparedSubmission> submission;
    if (m_lineageMode == MediaAudioLineageExecutionMode::SynchronizedReleasedAudio) {
        auto prepared = m_submittedLineage.prepareSubmission(
            m_pendingFrame->pts, m_pendingFrame->nb_samples, m_pendingFragments);
        if (!prepared) {
            return ::media::Result<MediaNodeProcessResult>::failure(prepared.error());
        }
        submission.emplace(std::move(prepared).value());
    }

    const int sendRet = m_codecApi->sendFrame(codecContext(), m_pendingFrame.get());
    if (sendRet == AVERROR(EAGAIN)) {
        submission.reset();
        auto receiveStatus = receivePackets(context);
        if (!receiveStatus) {
            return processProgress(::media::Status::failure(receiveStatus.error()));
        }
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
    }
    if (sendRet < 0) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            FFmpegGraphError::fromCode(sendRet, "avcodec_send_frame(audio queued)"));
    }
    if (!m_lineageState->startup.packetTraced) {
        if (m_lineageState->startup.submittedFrames == 0)
            m_lineageState->startup.firstSubmitReturnNs = mediaSteadyClockNowNs();
        ++m_lineageState->startup.submittedFrames;
    }
    if (submission) std::move(*submission).commit();
    if (m_activeOrigin && !m_pendingFragments.empty()) {
        m_submitObservation.observe(m_activeOrigin->generation,
            {m_pendingFragments.front().interval.begin, m_pendingFragments.back().interval.end,
             m_activeOrigin->outputSampleRate});
    }
    submission.reset();
    m_pendingFragments.clear();
    m_pendingFrame.reset();

    auto receiveStatus = receivePackets(context);
    if (!receiveStatus) {
        return ::media::Result<MediaNodeProcessResult>::failure(receiveStatus.error());
    }
    return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
}

::media::Result<bool> AudioEncodeNode::receivePackets(MediaGraphExecutionContext& context)
{
    while (true) {
        auto reservation = context.reservePayload(
            nodeId(), MediaStreamKind::Audio, MediaPayloadKind::Packet);
        if (!reservation) {
            if (reservation.error().code == ::media::ErrorCode::WouldBlock &&
                !m_flushPending) {
                m_receivePending = true;
            }
            return ::media::Result<bool>::failure(reservation.error());
        }
        auto packet = ::media::ffmpeg::makePacket();
        if (!packet) {
            return ::media::Result<bool>::failure(
                ::media::ErrorInfo::allocationFailed("AudioEncodeNode failed: av_packet_alloc returned null"));
        }

        const int ret = m_codecApi->receivePacket(codecContext(), packet.get());
        if (ret == AVERROR(EAGAIN)) return ::media::Result<bool>::success(false);
        if (ret == AVERROR_EOF) return ::media::Result<bool>::success(true);

        if (ret < 0) {
            return ::media::Result<bool>::failure(FFmpegGraphError::fromCode(ret, "avcodec_receive_packet(audio)"));
        }

        if (!m_lineageState->startup.packetTraced && !m_lineageState->startup.firstReceiveNs)
            m_lineageState->startup.firstReceiveNs = mediaSteadyClockNowNs();
        auto buffer = FFmpegBufferFactory::wrapPacket(*std::pmr::new_delete_resource(), std::move(packet), MediaStreamKind::Audio, std::nullopt);
        if (!buffer) {
            return ::media::Result<bool>::failure(buffer.error());
        }
        const auto footprint = buffer.value()->payloadFootprintBytes();
        if (!footprint || *footprint == 0) {
            return ::media::Result<bool>::failure(
                ::media::ErrorInfo::notInitialized(
                    "AudioEncodeNode packet lacks an exact payload footprint"));
        }
        if (auto status = reservation.value().shrinkToActual(*footprint);
            !status) {
            return ::media::Result<bool>::failure(status.error());
        }
        if (auto status = reservation.value().attachTo(*buffer.value());
            !status) {
            return ::media::Result<bool>::failure(status.error());
        }

        MediaTimeDescriptor timeDescriptor;
        timeDescriptor.timeBase = MediaRational{ codecContext()->time_base.num, codecContext()->time_base.den };
        buffer.value()->setTimeDescriptor(timeDescriptor);

        MediaBufferRef output = buffer.value();
        if (m_lineageMode == MediaAudioLineageExecutionMode::SynchronizedReleasedAudio) {
            if (!m_activeOrigin) {
                return ::media::Result<bool>::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "AudioEncodeNode packet has no active playback origin"));
            }
            auto mapped = m_submittedLineage.map(
                output->pts(), output->duration());
            if (!mapped) return ::media::Result<bool>::failure(mapped.error());
            if (!mapped.value()) {
                if (!m_lineageState->startup.packetTraced) ++m_lineageState->startup.primingPackets;
                continue;
            }
            m_packetObservation.observe(m_activeOrigin->generation,
                {mapped.value()->front().interval.begin, mapped.value()->back().interval.end,
                 m_activeOrigin->outputSampleRate});
            auto encoded = MediaEncodedAudioLineageBuffer::create(
                output, std::move(*mapped.value()), *m_activeOrigin);
            if (!encoded) return ::media::Result<bool>::failure(encoded.error());
            output = std::move(encoded).value();
        }
        if (!m_lineageState->startup.packetTraced) {
            m_lineageState->startup.packetTraced = true;
            mediaGraphDiagnosticLog(
                MediaGraphDiagnosticLevel::State,
                MediaGraphDiagnosticPhase::RuntimeNode,
                "audio_encode_trace stage=first_packet generation=" +
                    (m_activeOrigin ? std::to_string(m_activeOrigin->generation) : "none") +
                    " submitted_frames=" +
                    std::to_string(m_lineageState->startup.submittedFrames) +
                    " priming_packets=" + std::to_string(m_lineageState->startup.primingPackets) +
                    " first_submit_return_ns=" + std::to_string(m_lineageState->startup.firstSubmitReturnNs) +
                    " first_receive_ns=" + std::to_string(*m_lineageState->startup.firstReceiveNs) +
                    " packet_ready_ns=" + std::to_string(mediaSteadyClockNowNs()));
        }
        auto pushStatus = emitOutput(context, "packet", output);
        if (!pushStatus) {
            if (pushStatus.error().code == ::media::ErrorCode::WouldBlock && !m_flushPending) m_receivePending = true;
            return ::media::Result<bool>::failure(pushStatus.error());
        }
    }
}

::media::Status AudioEncodeNode::reopenEncoder(MediaGraphExecutionContext& context)
{
    const auto& old = *codecContext();
    auto parameters = FFmpegCodecParametersMaterializer::fromContext(old);
    if (!parameters) return ::media::Status::failure(parameters.error());
    const auto& previous = *parameters.value();
    const auto* implementation = old.codec;
    const auto timeBase = old.time_base;
    const auto delay = old.delay;
    const auto minRate = old.rc_min_rate;
    const auto maxRate = old.rc_max_rate;
    const auto bufferSize = old.rc_buffer_size;
    m_lineageState->resetCodecBinding();
    if (auto released = releaseExclusiveCodecContext(); !released) return released;

    auto opened = AudioCodecResolverNode::buildEncoderContext(nodeOptions(context));
    if (!opened) return ::media::Status::failure(opened.error());
    const auto& next = *opened.value();
#if LIBAVUTIL_VERSION_MAJOR >= 57
    const bool sameLayout = av_channel_layout_compare(&next.ch_layout, &previous.ch_layout) == 0;
#else
    const bool sameLayout = next.channels == previous.channels && next.channel_layout == previous.channel_layout;
#endif
    if (next.codec != implementation || next.profile != previous.profile ||
        next.sample_fmt != previous.format || next.sample_rate != previous.sample_rate ||
        next.frame_size != previous.frame_size || next.initial_padding != previous.initial_padding ||
        next.delay != delay || next.bit_rate != previous.bit_rate ||
        next.rc_min_rate != minRate || next.rc_max_rate != maxRate || next.rc_buffer_size != bufferSize ||
        av_cmp_q(next.time_base, timeBase) != 0 || !sameLayout ||
        next.extradata_size != previous.extradata_size ||
        (next.extradata_size > 0 && std::memcmp(next.extradata, previous.extradata,
            static_cast<std::size_t>(next.extradata_size)) != 0)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Reopened audio encoder differs from the published audio configuration"));
    }
    auto owner = FFmpegBufferFactory::wrapCodecContext(std::move(opened).value(), std::nullopt);
    if (!owner) return ::media::Status::failure(owner.error());
    if (!tryBindCodecContext(owner.value())) return ::media::Status::failure(
        ::media::ErrorInfo::internalError("Reopened audio encoder has no codec context"));
    m_lineageState->bindCodec(owner.value(), codecContext());
    m_lineageState->needsFreshEncoder = false;
    return ::media::Status::success();
}

::media::Result<MediaNodeProcessResult> AudioEncodeNode::continueFlush(MediaGraphExecutionContext& context)
{
    if (m_frameQueue.configured() &&
        (m_pendingFrame || m_frameQueue.queuedSamples() > 0)) {
        return encodeQueuedFrame(context, true);
    }
    if (!m_flushSent) {
        const int sendRet = m_codecApi->sendFrame(codecContext(), nullptr);
        if (sendRet == 0 || sendRet == AVERROR_EOF) m_flushSent = true;
        else if (sendRet != AVERROR(EAGAIN))
            return ::media::Result<MediaNodeProcessResult>::failure(
                FFmpegGraphError::fromCode(sendRet, "avcodec_send_frame(audio flush)"));
    }
    auto drain = receivePackets(context);
    if (!drain) return processProgress(::media::Status::failure(drain.error()));
    if (!drain.value()) return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
    if (m_lineageMode == MediaAudioLineageExecutionMode::SynchronizedReleasedAudio) {
        if (auto status = m_submittedLineage.finish(); !status) {
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
        }
        if (auto status = m_frameQueue.finishLineage(); !status) {
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
        }
    }
    mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
        "audio_encode_trace stage=codec_drained node=" + std::to_string(nodeId().value) +
        " kind=" + (m_flushIsEof ? "eof" : m_flushBuffer->isFlush() ? "flush" : "end_generation"));
    const bool eof = m_flushIsEof;
    MediaBufferRef terminal = std::move(m_flushBuffer);
    m_flushPending = false;
    m_flushIsEof = false;
    m_flushSent = false;
    if (eof) { m_lineageState->terminals.markEof("frame"); m_lineageState->eofEmitted = true; }
    if (auto freshness = m_lineageState->authorizeRetainedControl(terminal);
        !freshness) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            freshness.error());
    }
    auto status = emitOutput(context, "packet", terminal);
    return eof ? processFinished(std::move(status)) : processProgress(std::move(status));
}

} // namespace media::ffmpeg::graph
