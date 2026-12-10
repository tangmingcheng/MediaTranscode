#include "internal/graph/utils/MediaCleanupError.h"
#include "internal/graph/nodes/video/VideoEncodeNode.h"

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/diagnostics/MediaAccessUnitProcessingTrace.h"
#include "internal/graph/runtime/ffmpeg/FFmpegBufferFactory.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketView.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketPayloadFootprint.h"
#include "internal/graph/nodes/MediaRequiredNodeOptions.h"
#include "internal/graph/nodes/video/MediaVideoFrameContractValidator.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/sync/MediaCanonicalVideoFrameBuffer.h"
#include "internal/graph/sync/lineage/MediaFfmpegLineageToken.h"
#include "internal/graph/runtime/ffmpeg/MediaFfmpegPayloadOwnership.h"
#include "internal/graph/sync/lineage/MediaVideoLineageCopyOpaqueOption.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/pixdesc.h>
}

#include <sstream>
#include <string>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

::media::Status rescaleFrameForEncoder(AVFrame& frame,
                                       const MediaRational& source,
                                       AVRational target)
{
    if (!source.isKnown() || target.num <= 0 || target.den <= 0) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoEncodeNode requires explicit source and encoder time bases"));
    }
    const AVRational sourceTimeBase{source.num, source.den};
    if (frame.pts != AV_NOPTS_VALUE) {
        frame.pts = av_rescale_q(frame.pts, sourceTimeBase, target);
    }
    if (frame.pkt_dts != AV_NOPTS_VALUE) {
        frame.pkt_dts = av_rescale_q(frame.pkt_dts, sourceTimeBase, target);
    }
    if (frame.duration > 0) {
        frame.duration = av_rescale_q(frame.duration, sourceTimeBase, target);
    }
    return ::media::Status::success();
}

} // namespace

VideoEncodeLineageState::VideoEncodeLineageState(
    std::shared_ptr<MediaCodecLineageRegistry> registry,
    std::shared_ptr<MediaVideoEncoderCodecApi> codecApi) noexcept
    : MediaVideoLineageState(std::move(registry))
    , m_codecApi(std::move(codecApi))
{
}

void VideoEncodeLineageState::bindCodec(
    MediaBufferRef owner, AVCodecContext* context) noexcept
{
    m_codecOwner = std::move(owner);
    m_codecContext = context;
    codecUsedSinceReset = false;
}

void VideoEncodeLineageState::resetCodecBinding() noexcept
{
    encodedProgress.revoke();
    m_codecContext = nullptr;
    m_codecOwner.reset();
}

void VideoEncodeLineageState::clearOwnedLineage(
    const MediaAvGenerationPurge&) noexcept
{
    // The purge callback cannot fail or reopen the base node's codec owner.
    // Keep its storage charged and forbid further codec I/O until the owning
    // worker executes the prepared reset contract. Shutdown releases it instead.
    codecResetPending = codecResetPending || (m_codecContext && codecUsedSinceReset);
    clearLineageStorage();
}

void VideoEncodeLineageState::clearLineageStorage() noexcept
{
    encodedProgress.suspendForReset();
    pendingInputObservation = {};
    pendingPresentationProgress.reset();
    av_buffer_unref(&pendingSubmissionLineage);
    for (AVBufferRef* opaque : submissionOrderLineage) {
        av_buffer_unref(&opaque);
    }
    submissionOrderLineage.clear();
    terminals.reset();
    eofEmitted = false;
    receivePending = false;
    flushPending = false;
    flushIsEof = false;
    flushSent = false;
    flushBuffer.reset();
    pendingFrame.reset();
    pendingPayloadCredit.reset();
    pendingLineage.reset();
    lineageGenerations.clear();
    generationStartPending = true;
    firstGenerationPacketPending = true;
}

void VideoEncodeLineageState::resetForLifecycle() noexcept
{
    auto lineageLock = lock();
    clearLineageStorage();
    resetGenerationLifecycle();
    resetCodecBinding();
    codecResetPending = false;
    codecUsedSinceReset = false;
}
namespace {

std::string optionValue(const MediaNodeOptions* options, const std::string& key, std::string missingValue = {})
{
    return options ? options->value(key, std::move(missingValue)) : std::move(missingValue);
}

std::string pixelFormatName(int format)
{
    const char* name = av_get_pix_fmt_name(static_cast<AVPixelFormat>(format));
    return name ? std::string(name) : std::string("unknown");
}

std::string codecName(const AVCodecContext* context)
{
    if (!context) {
        return "unknown";
    }
    if (context->codec && context->codec->name) {
        return context->codec->name;
    }
    const char* name = avcodec_get_name(context->codec_id);
    return name ? std::string(name) : std::string("unknown");
}

void encodeLog(MediaGraphDiagnosticLevel level, const std::string& message)
{
    mediaGraphDiagnosticLog(level,
                            MediaGraphDiagnosticPhase::RuntimeNode,
                            std::string("video_encode.") + message);
}

::media::Status validateEncoderContextAgainstPlan(const MediaHardwareDescriptor& contract,
                                         const AVCodecContext* encoderContext,
                                         const AVFrame* frame)
{
    if (!encoderContext || !frame) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoEncodeNode requires valid encoder context and frame"));
    }

    if (contract.requiresHardwareFramesContext && !encoderContext->hw_frames_ctx) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoEncodeNode planner requires hardware encoder but encoder hw_frames_ctx is not set"));
    }

    if (encoderContext->pix_fmt != AV_PIX_FMT_NONE && frame->format != encoderContext->pix_fmt) {
        std::ostringstream out;
        out << "VideoEncodeNode planner requires frame format " << pixelFormatName(encoderContext->pix_fmt)
            << " but input frame format is " << pixelFormatName(frame->format);
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(out.str()));
    }

    return ::media::Status::success();
}

} // namespace

VideoEncodeNode::VideoEncodeNode(MediaNodeId nodeId)
    : FFmpegCodecNodeRuntime(nodeId, staticKind(), "VideoEncodeNode")
    , m_codecApi(makeMediaVideoEncoderCodecApi())
    , m_lineageState(std::make_shared<VideoEncodeLineageState>(
          nullptr, m_codecApi))
{
}

VideoEncodeNode::VideoEncodeNode(
    MediaNodeId nodeId,
    std::shared_ptr<MediaCodecLineageRegistry> lineageRegistry)
    : FFmpegCodecNodeRuntime(nodeId, staticKind(), "VideoEncodeNode")
    , m_lineageRegistry(std::move(lineageRegistry))
    , m_codecApi(makeMediaVideoEncoderCodecApi())
    , m_lineageState(std::make_shared<VideoEncodeLineageState>(
          m_lineageRegistry, m_codecApi))
{
}

VideoEncodeNode::VideoEncodeNode(
    MediaNodeId nodeId,
    std::shared_ptr<MediaCodecLineageRegistry> lineageRegistry,
    std::shared_ptr<MediaVideoEncoderCodecApi> codecApi)
    : FFmpegCodecNodeRuntime(nodeId, staticKind(), "VideoEncodeNode")
    , m_lineageRegistry(std::move(lineageRegistry))
    , m_codecApi(std::move(codecApi))
    , m_lineageState(std::make_shared<VideoEncodeLineageState>(
          m_lineageRegistry, m_codecApi))
{
}

MediaNodeKind VideoEncodeNode::staticKind() noexcept
{
    return MediaNodeKind::VideoEncode;
}

std::string_view VideoEncodeNode::generationPurgeIdentity() noexcept
{
    return "video_encode";
}

std::shared_ptr<MediaAvGenerationPurgeTarget>
VideoEncodeNode::generationPurgeTarget() const noexcept
{
    return m_lineageState->synchronized() ? m_lineageState : nullptr;
}

bool VideoEncodeNode::pendingOutputIsCurrent(const MediaBufferRef& buffer) const noexcept
{
    const auto lineage = FFmpegPacketView::canonicalLineage(buffer);
    return m_lineageState->pendingOutputIsCurrent(
        buffer, lineage ? std::optional<std::uint64_t>(lineage->generation)
                        : std::nullopt);
}

::media::Status VideoEncodeNode::start(MediaGraphExecutionContext& context)
{
    resetRuntimeState();
    auto contract = MediaVideoFrameContractValidator::contractFromOptions(
        nodeOptions(context), "encoder.pipeline.input", "VideoEncodeNode");
    if (!contract) return ::media::Status::failure(contract.error());
    m_inputContract = std::move(contract).value();
    if (!parseMediaVideoEncoderAbortPolicy(
            nodeOptions(context)->value("video_encode.abort_policy"),
            m_abortPolicy)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoEncodeNode requires planner encoder abort policy"));
    }
    if (m_lineageRegistry) {
        auto forceKeyFrame = requiredBoolNodeOption(
            nodeOptions(context), "VideoEncodeNode",
            "video_encode.force_generation_start_key_frame");
        if (!forceKeyFrame) {
            return ::media::Status::failure(forceKeyFrame.error());
        }
        m_forceGenerationStartKeyFrame = forceKeyFrame.value();
        auto copyOpaque = parseMediaVideoLineageCopyOpaqueOption(
            nodeOptions(context), "video.lineage.encoder_copy_opaque");
        if (!copyOpaque) {
            return ::media::Status::failure(copyOpaque.error());
        }
        m_copyOpaqueLineage = copyOpaque.value();
    }
    return FFmpegCodecNodeRuntime::start(context);
}
void VideoEncodeNode::abort(MediaGraphExecutionContext& context) noexcept
{
    {
        auto lineageLock = m_lineageState->lock();
        if (m_abortPolicy == MediaVideoEncoderAbortPolicy::DrainThenAbort &&
            hasCodecContext() && m_codecApi && !m_lineageState->codecResetPending) {
            auto status = ::media::Status::success();
            try { status = drainEncoderForStop(); }
            catch (const std::bad_alloc&) {
                status = ::media::Status::failure(::media::ErrorInfo{::media::ErrorCode::AllocationFailed, 0, {}});
            } catch (...) {
                status = ::media::Status::failure(::media::ErrorInfo{::media::ErrorCode::InternalError, 0, {}});
            }
            if (!status) {
                try {
                    mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
                        MediaGraphDiagnosticPhase::RuntimeLifecycle,
                        "video_encode.abort_drain_failed error=" + status.error().describe());
                } catch (...) {
                    // The configured drain was attempted; diagnostic failure must
                    // not prevent the required codec release and lineage reset.
                }
            }
        }
        FFmpegCodecNodeRuntime::abort(context);
    }
    resetRuntimeState();
}
void VideoEncodeNode::resetRuntimeState() noexcept
{
    m_firstFrameDiagnosticEmitted = false;
    m_firstSubmitDiagnosticEmitted = false;
    m_firstPacketDiagnosticEmitted = false;
    m_firstPacketFootprintDiagnosticEmitted = false;
    m_executionObservation.log(nodeId().value);
    m_executionObservation = {};
    m_sendWouldBlock.reset();
    m_forceGenerationStartKeyFrame.reset();
    m_copyOpaqueLineage.reset();
    m_abortPolicy = MediaVideoEncoderAbortPolicy::Unknown;
    m_inputContract.reset();
    m_drmPrimeFrames = 0;
    m_softwareFrames = 0;
    m_reopenRecipe.reset();
    m_preparationStorageOwner.reset();
    m_openedReadback.reset();
    m_preparedCompletion.reset();
    m_lineageState->resetForLifecycle();
}

::media::Status VideoEncodeNode::attachPendingLineage()
{
    if (!m_lineageState->pendingFrame ||
        m_lineageState->pendingFrame->opaque_ref ||
        (!m_lineageState->pendingPayloadCredit && !m_lineageRegistry)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "VideoEncodeNode requires one unowned frame payload credit"));
    }
    if (m_lineageState->pendingPayloadCredit) {
        auto retained = retainMediaFfmpegPayload(*m_lineageState->pendingFrame,
                                                {m_lineageState->pendingPayloadCredit, nullptr, MediaRuntimeLineageAllocation{}});
        if (!retained) return retained;
        m_lineageState->pendingPayloadCredit.reset();
    }
    if (!m_lineageRegistry) return ::media::Status::success();
    if (!m_lineageState->pendingLineage) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "VideoEncodeNode requires canonical input lineage"));
    }
    auto encoded = m_lineageState->encodedProgress.prepare(
        m_lineageState->pendingLineage, m_lineageState->pendingPresentationProgress,
        m_lineageState->pendingFrame->pts);
    if (!encoded) return ::media::Status::failure(encoded.error());
    auto token = m_lineageRegistry->submit(std::move(encoded).value());
    if (!token) return ::media::Status::failure(token.error());
    auto opaque = makeMediaFfmpegCodecOpaque(std::move(token).value());
    if (!opaque) return ::media::Status::failure(opaque.error());
    if (!m_copyOpaqueLineage || *m_copyOpaqueLineage) {
        m_lineageState->pendingFrame->opaque_ref = opaque.value();
    } else {
        if (m_lineageState->pendingSubmissionLineage) {
            av_buffer_unref(&opaque.value());
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "VideoEncodeNode already owns pending submission lineage"));
        }
        m_lineageState->pendingSubmissionLineage = opaque.value();
    }
    if (m_lineageState->pendingLineage) {
        m_lineageState->lineageGenerations.insert(
            m_lineageState->pendingLineage->generation);
    }
    m_lineageState->pendingLineage.reset();
    m_lineageState->pendingPresentationProgress.reset();
    m_lineageState->pendingPayloadCredit.reset();
    return ::media::Status::success();
}

::media::Result<MediaNodeProcessResult> VideoEncodeNode::onProcess(MediaGraphExecutionContext& context)
{
    if (hasCodecContext() && !codecMetadataPublished())
        return processProgress(publishCodecMetadata(context));
    auto lineageLock = m_lineageState->lock();
    // Purge retires registry entries and local frames under this same lock.
    // Complete its backend reset before any old codec receive or new input.
    if (m_lineageState->codecResetPending) {
        if (auto status = resetEncoder(); !status)
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
        m_lineageState->codecResetPending = false;
    }
    if (auto status = m_lineageState->encodedProgress.resumeAfterReset(); !status)
        return ::media::Result<MediaNodeProcessResult>::failure(status.error());
    if (m_lineageState->flushPending) {
        return continueFlush(context);
    }
    if (m_lineageState->receivePending) {
        auto receiveResult = receivePackets(context);
        if (!receiveResult) return processProgress(::media::Status::failure(receiveResult.error()));
        m_lineageState->receivePending = false;
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
    }
    if (m_lineageState->pendingFrame) return submitPendingFrame(context);
    if (m_lineageState->terminals.finished()) {
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
    }

    auto input = tryPopFirstInputOptional(context);
    if (!input) {
        return ::media::Result<MediaNodeProcessResult>::failure(input.error());
    }
    if (!input.value()) {
        MediaChannel* frameInput = context.findInputChannel(nodeId(), "frame");
        if (frameInput && frameInput->drained()) {
            m_lineageState->terminals.markClosed("frame");
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
        }
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::waiting());
    }

    const MediaBufferRef& buffer = *input.value();
    const auto dequeuedSteadyNs = mediaAccessUnitObservationNow();
    if (tryBindCodecContext(buffer)) {
        m_lineageState->bindCodec(buffer, codecContext());
        const auto* metadata = dynamic_cast<const FFmpegCodecContextBuffer*>(buffer.get());
        const auto* prepared = metadata && metadata->preparedEncoder()
            ? &*metadata->preparedEncoder() : nullptr;
        m_reopenRecipe = metadata->encoderRecipe();
        m_preparationStorageOwner = metadata->preparationStorageOwner();
        m_preparedCompletion = metadata->preparedEncoder();
        auto readback = MediaVideoEncoderReadback::capture(*codecContext());
        if (!readback) return ::media::Result<MediaNodeProcessResult>::failure(readback.error());
        m_openedReadback = std::move(readback).value();
        const auto propagation = !m_copyOpaqueLineage ? MediaVideoLineagePropagation::Unknown
            : *m_copyOpaqueLineage ? MediaVideoLineagePropagation::CodecCopyOpaque
                                 : MediaVideoLineagePropagation::SubmissionOrder;
        if (auto status = m_lineageState->encodedProgress.bind(prepared, *codecContext(), propagation); !status)
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
        const AVCodecContext* encoder = codecContext();
        encodeLog(MediaGraphDiagnosticLevel::State,
                  std::string("bind_encoder codec=") + codecName(encoder) +
                      " pix_fmt=" + pixelFormatName(encoder ? encoder->pix_fmt : AV_PIX_FMT_NONE) +
                      " rate_control=" + optionValue(
                          nodeOptions(context),
                          MediaTranscodeOptionKey::PlannedVideoRateControl,
                          "missing") +
                      " bitrate=" + std::to_string(
                          encoder ? encoder->bit_rate : 0) +
                      " min_bitrate=" + std::to_string(
                          encoder ? encoder->rc_min_rate : 0) +
                      " max_bitrate=" + std::to_string(
                          encoder ? encoder->rc_max_rate : 0) +
                      " buffer_size=" + std::to_string(
                          encoder ? encoder->rc_buffer_size : 0) +
                      " fps=" + std::to_string(
                          encoder ? encoder->framerate.num : 0) + "/" +
                          std::to_string(
                          encoder ? encoder->framerate.den : 0) +
                      " gop=" + std::to_string(
                          encoder ? encoder->gop_size : 0) +
                      " frame_kind=" + optionValue(nodeOptions(context), "encoder.pipeline.frame_kind", "software") +
                      " hwaccel=" + optionValue(nodeOptions(context), "encoder.pipeline.hwaccel", "none") +
                      " hw_device_ctx=" + (encoder && encoder->hw_device_ctx ? "set" : "none") +
                      " hw_frames_ctx=" + (encoder && encoder->hw_frames_ctx ? "set" : "none"));
        auto emitStatus = publishCodecMetadata(context);
        if (!emitStatus) {
            return processProgress(std::move(emitStatus));
        }
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
    }

    if (!hasCodecContext()) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::notInitialized("VideoEncodeNode requires codec context before frames"));
    }

    auto endGeneration = mediaEndGeneration(buffer);
    if (!endGeneration) return ::media::Result<MediaNodeProcessResult>::failure(endGeneration.error());
    if (endGeneration.value()) {
        auto admitted = m_lineageState->admitGenerationEnd(buffer);
        if (!admitted) return ::media::Result<MediaNodeProcessResult>::failure(admitted.error());
        if (admitted.value() == MediaVideoLineageGenerationDisposition::DropStale)
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
        if (!m_reopenRecipe || m_reopenRecipe->generationReset == MediaVideoEncoderGenerationReset::Unknown)
            return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::notInitialized("Video generation end requires an opened reset contract"));
    }
    if (buffer->isEof() || buffer->isFlush() || endGeneration.value()) {
        const bool eof = buffer->isEof();
        if (eof && m_lineageState->eofEmitted) {
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
        }
        m_lineageState->flushPending = true;
        m_lineageState->flushIsEof = eof;
        m_lineageState->flushSent = false;
        m_lineageState->flushBuffer = buffer;
        return continueFlush(context);
    }

    const AVFrame* frame = FFmpegFrameView::frame(buffer);
    if (!frame) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument("VideoEncodeNode expected frame buffer"));
    }
    const auto& inputPayloadCredit = FFmpegFrameView::payloadCredit(buffer);
    if (!inputPayloadCredit && context.payloadCreditsRequired()) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoEncodeNode input frame lacks payload credit ownership"));
    }

    if (!m_inputContract) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::notInitialized("VideoEncodeNode input frame contract is not bound"));
    }
    auto validateStatus = validateEncoderContextAgainstPlan(*m_inputContract, codecContext(), frame);
    if (!validateStatus) {
        return ::media::Result<MediaNodeProcessResult>::failure(validateStatus.error());
    }
    auto facts = MediaVideoFrameContractValidator::validate(
        *frame, *m_inputContract, "VideoEncodeNode encode input");
    if (!facts) return ::media::Result<MediaNodeProcessResult>::failure(facts.error());
    m_drmPrimeFrames += facts.value().drmPrime ? 1U : 0U;
    m_softwareFrames += facts.value().software ? 1U : 0U;
    if (!m_firstFrameDiagnosticEmitted) {
        encodeLog(MediaGraphDiagnosticLevel::State,
                  "input_contract " + MediaVideoFrameContractValidator::describe(*frame, facts.value()));
    }
    ::media::ffmpeg::FramePtr pendingFrame(av_frame_clone(frame));
    if (!pendingFrame) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::allocationFailed("VideoEncodeNode failed to clone input frame"));
    }
    auto rescaleStatus = rescaleFrameForEncoder(
        *pendingFrame, buffer->timeDescriptor().timeBase, codecContext()->time_base);
    if (!rescaleStatus) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            rescaleStatus.error());
    }
    std::shared_ptr<const MediaCanonicalLineage> pendingLineage;
    if (m_lineageRegistry) {
        pendingLineage = FFmpegFrameView::canonicalLineage(buffer);
        if (!pendingLineage) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "VideoEncodeNode requires canonical frame lineage"));
        }
        auto disposition = m_lineageState->classifyObservation(
            pendingLineage->generation);
        if (!disposition) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                disposition.error());
        }
        if (disposition.value() ==
            MediaVideoLineageGenerationDisposition::DropStale) {
            return processProgress();
        }
        if (auto status = m_lineageState->observe(pendingLineage->generation);
            !status) {
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
        }
    }

    m_lineageState->pendingFrame = std::move(pendingFrame);
    m_lineageState->pendingPayloadCredit = inputPayloadCredit;
    m_lineageState->pendingLineage = std::move(pendingLineage);
    const auto* canonicalFrame = dynamic_cast<const MediaCanonicalVideoFrameBuffer*>(buffer.get());
    m_lineageState->pendingInputObservation = {
        canonicalFrame ? canonicalFrame->diagnosticCreatedSteadyNs() : std::nullopt, dequeuedSteadyNs};
    m_lineageState->pendingPresentationProgress = canonicalFrame
        ? canonicalFrame->presentationProgress() : std::nullopt;

    return submitPendingFrame(context);
}

::media::Result<MediaNodeProcessResult> VideoEncodeNode::submitPendingFrame(
    MediaGraphExecutionContext& context)
{
    AVFrame* frame = m_lineageState->pendingFrame.get();
    if (m_recoveryRequest && m_recoveryRequest->exchange(false, std::memory_order_relaxed)) {
        frame->pict_type = AV_PICTURE_TYPE_I;
        frame->flags |= AV_FRAME_FLAG_KEY;
        encodeLog(MediaGraphDiagnosticLevel::State, "output recovery requested intra frame pts=" +
                  std::to_string(frame->pts));
    }
    if (auto status = m_lineageState->encodedProgress.validateConfiguration(*codecContext()); !status)
        return ::media::Result<MediaNodeProcessResult>::failure(status.error());
    if (m_lineageRegistry) {
        if (!m_forceGenerationStartKeyFrame) {
            return processProgress(::media::Status::failure(
                ::media::ErrorInfo::notInitialized(
                    "VideoEncodeNode requires planner generation-start key-frame policy")));
        }
        if (m_lineageState->generationStartPending &&
            *m_forceGenerationStartKeyFrame) {
            frame->pict_type = AV_PICTURE_TYPE_I;
            frame->flags |= AV_FRAME_FLAG_KEY;
            std::ostringstream out;
            out << "generation_start_key_frame pts=" << frame->pts;
            if (m_lineageState->pendingLineage) {
                out << " generation="
                    << m_lineageState->pendingLineage->generation;
            }
            encodeLog(MediaGraphDiagnosticLevel::State, out.str());
        }
    }
    if ((m_lineageRegistry || m_lineageState->pendingPayloadCredit) &&
        !m_lineageState->pendingFrame->opaque_ref &&
        !m_lineageState->pendingSubmissionLineage) {
        auto attached = attachPendingLineage();
        if (!attached) return processProgress(std::move(attached));
    }

    if (!m_firstFrameDiagnosticEmitted) {
        std::ostringstream out;
        out << "first_frame pts=" << frame->pts;
        if (m_lineageState->pendingLineage) {
            out << " generation=" << m_lineageState->pendingLineage->generation;
        } else {
            out << " generation=attached";
        }
        encodeLog(MediaGraphDiagnosticLevel::State, out.str());
        m_firstFrameDiagnosticEmitted = true;
    }

    auto decision = mediaGraphDiagnosticSample(MediaGraphDiagnosticLevel::Flow,
                                               "video_encode.frame");
    if (decision.shouldLog) {
        std::ostringstream out;
        out << "frame seq=" << decision.sequence
            << " codec=" << codecName(codecContext())
            << " encoder_fmt=" << pixelFormatName(codecContext()->pix_fmt)
            << " frame_fmt=" << pixelFormatName(frame->format)
            << " frame_hw=" << (frame->hw_frames_ctx ? "set" : "none")
            << " encoder_hw_frames=" << (codecContext()->hw_frames_ctx ? "set" : "none")
            << " pts=" << frame->pts
            << " size=" << frame->width << "x" << frame->height;
        encodeLog(MediaGraphDiagnosticLevel::Flow, out.str());
    }

    if (!m_codecApi) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::notInitialized("VideoEncodeNode codec API is missing"));
    }
    std::optional<MediaCodecSendInterval> acceptedInterval;
    const int sendRet = m_executionObservation.measure(frame->pts, acceptedInterval, [&] {
        return m_codecApi->sendFrame(codecContext(), frame);
    });
    const bool sendWouldBlock = sendRet == AVERROR(EAGAIN);
    if (!m_firstSubmitDiagnosticEmitted) {
        encodeLog(MediaGraphDiagnosticLevel::State,
                  std::string("first_submit result=") +
                      (sendRet == 0 ? "accepted" :
                       sendWouldBlock ? "would_block" : "failed"));
        m_firstSubmitDiagnosticEmitted = true;
    }
    if (m_sendWouldBlock && *m_sendWouldBlock != sendWouldBlock) {
        encodeLog(MediaGraphDiagnosticLevel::State,
                  std::string("submit_transition state=") +
                      (sendWouldBlock ? "would_block" : "accepted"));
    }
    m_sendWouldBlock = sendWouldBlock;
    if (sendRet < 0 && sendRet != AVERROR(EAGAIN)) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            FFmpegGraphError::fromCode(sendRet, "avcodec_send_frame(video)"));
    }
    if (sendRet == 0) {
        m_lineageState->codecUsedSinceReset = true;
        if (acceptedInterval) acceptedInterval->input = m_lineageState->pendingInputObservation;
        if (m_lineageRegistry && mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) {
            const auto* opaque = m_lineageState->pendingSubmissionLineage
                ? m_lineageState->pendingSubmissionLineage : frame->opaque_ref;
            m_lineageRegistry->observeAcceptedSend(opaque, frame->pts, codecContext()->time_base.num,
                codecContext()->time_base.den, acceptedInterval);
            if (m_lineageState->generationStartPending) {
                if (const auto token = mediaCodecTokenIdentity(opaque)) {
                    std::ostringstream out;
                    out << "generation_first_accepted_frame generation=" << token->generation
                        << " token=" << token->identifier << " pts=" << frame->pts
                        << " pict_type=" << frame->pict_type;
                    encodeLog(MediaGraphDiagnosticLevel::State, out.str());
                }
            }
        }
        if (m_lineageState->pendingSubmissionLineage) {
            m_lineageState->submissionOrderLineage.push_back(
                m_lineageState->pendingSubmissionLineage);
            m_lineageState->pendingSubmissionLineage = nullptr;
        }
        m_lineageState->pendingFrame.reset();
        m_lineageState->generationStartPending = false;
    }

    auto receiveStatus = receivePackets(context);
    if (!receiveStatus) {
        return ::media::Result<MediaNodeProcessResult>::failure(receiveStatus.error());
    }
    return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
}

::media::Status VideoEncodeNode::stop(MediaGraphExecutionContext& context)
{
    auto status = ::media::Status::success();
    {
        auto lineageLock = m_lineageState->lock();
        if (hasCodecContext() && !m_lineageState->codecResetPending) {
            if (auto status = drainEncoderForStop(); !status) {
                return status;
            }
        }
        std::ostringstream summary;
        summary << "video_encode.zero_copy_summary drm_prime=" << m_drmPrimeFrames
                << " software_frame=" << m_softwareFrames;
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
                                MediaGraphDiagnosticPhase::RuntimeLifecycle,
                                summary.str());
        status = FFmpegCodecNodeRuntime::stop(context);
    }
    resetRuntimeState();
    return status;
}

::media::Result<bool> VideoEncodeNode::receivePackets(MediaGraphExecutionContext& context)
{
    while (true) {
        auto reservation = context.reservePayload(
            nodeId(), MediaStreamKind::Video, MediaPayloadKind::Packet);
        if (reservation || reservation.error().code == ::media::ErrorCode::WouldBlock)
            m_executionObservation.observePayloadAdmission(!reservation);
        if (!reservation) {
            if (reservation.error().code == ::media::ErrorCode::WouldBlock &&
                !m_lineageState->flushPending) {
                m_lineageState->receivePending = true;
            }
            return ::media::Result<bool>::failure(reservation.error());
        }
        auto packet = ::media::ffmpeg::makePacket();
        if (!packet) {
            return ::media::Result<bool>::failure(
                ::media::ErrorInfo::allocationFailed("VideoEncodeNode failed: av_packet_alloc returned null"));
        }

        const auto receiveBegin = mediaAccessUnitObservationNow();
        const int ret = m_codecApi->receivePacket(codecContext(), packet.get());
        const auto encodedAt = std::chrono::steady_clock::now();
        const auto receiveEnd = mediaAccessUnitObservationNow();
        if (ret == AVERROR(EAGAIN)) {
            return ::media::Result<bool>::success(false);
        }
        if (ret == AVERROR_EOF) {
            return ::media::Result<bool>::success(true);
        }

        if (ret < 0) {
            return ::media::Result<bool>::failure(
                FFmpegGraphError::fromCode(ret, "avcodec_receive_packet(video)"));
        }

        if (!m_firstPacketDiagnosticEmitted) {
            std::ostringstream out;
            const auto receivedFootprint =
                ffmpegPacketPayloadFootprintBytes(*packet);
            out << "first_packet pts=" << packet->pts
                << " dts=" << packet->dts
                << " duration=" << packet->duration
                << " size=" << packet->size
                << " side_data_elems=" << packet->side_data_elems
                << " received_footprint="
                << (receivedFootprint
                        ? std::to_string(*receivedFootprint)
                        : std::string("unknown"));
            for (int index = 0; index < packet->side_data_elems; ++index) {
                const auto& sideData = packet->side_data[index];
                const char* name = av_packet_side_data_name(sideData.type);
                out << " side_data[" << index << "]="
                    << (name ? name : "unknown") << ":" << sideData.size;
            }
            encodeLog(MediaGraphDiagnosticLevel::State, out.str());
            m_firstPacketDiagnosticEmitted = true;
        }

        auto decision = mediaGraphDiagnosticSample(MediaGraphDiagnosticLevel::Flow,
                                                   "video_encode.packet");
        if (decision.shouldLog) {
            std::ostringstream out;
            out << "packet seq=" << decision.sequence
                << " codec=" << codecName(codecContext())
                << " pts=" << packet->pts
                << " dts=" << packet->dts
                << " duration=" << packet->duration
                << " size=" << packet->size;
            encodeLog(MediaGraphDiagnosticLevel::Flow, out.str());
        }

        std::shared_ptr<const MediaCanonicalLineage> lineage;
        std::optional<MediaVideoDecodeProgress> decodeProgress;
        std::optional<MediaCodecTokenObservation> tokenObservation;
        if (m_lineageRegistry && mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) {
            tokenObservation.emplace();
            tokenObservation->encoderNode = nodeId().value;
            tokenObservation->packetToken = mediaCodecTokenIdentity(packet->opaque_ref);
            tokenObservation->packetPts = packet->pts;
            tokenObservation->packetDts = packet->dts;
            tokenObservation->packetBytes = packet->size;
            tokenObservation->copyOpaque = m_copyOpaqueLineage;
        }
        if (m_lineageRegistry) {
            AVBufferRef* lineageOpaque = packet->opaque_ref;
            if (m_copyOpaqueLineage && !*m_copyOpaqueLineage) {
                if (m_lineageState->submissionOrderLineage.empty()) {
                    return ::media::Result<bool>::failure(
                        ::media::ErrorInfo::invalidArgument(
                            "Submission-order encoder lineage has no pending token"));
                }
                lineageOpaque = m_lineageState->submissionOrderLineage.front();
                m_lineageState->submissionOrderLineage.pop_front();
            }
            auto resolved = m_lineageRegistry->resolveOutput<MediaVideoEncodeLineage>(
                lineageOpaque, tokenObservation ? &*tokenObservation : nullptr);
            if (lineageOpaque != packet->opaque_ref) {
                av_buffer_unref(&lineageOpaque);
            }
            if (!resolved) return ::media::Result<bool>::failure(resolved.error());
            if (resolved.value()) {
                if (auto valid = m_lineageState->encodedProgress.validateConfiguration(*codecContext()); !valid)
                    return ::media::Result<bool>::failure(valid.error());
                auto progress = m_lineageState->encodedProgress.complete(*resolved.value(), *packet);
                if (!progress) return ::media::Result<bool>::failure(progress.error());
                decodeProgress = progress.value();
                lineage = std::move(resolved.value()->canonical);
            }
            av_buffer_unref(&packet->opaque_ref);
            if (!lineage) continue;
            if (m_lineageState->firstGenerationPacketPending) {
                m_lineageState->firstGenerationPacketPending = false;
                if (tokenObservation) {
                    std::ostringstream out;
                    out << "generation_first_encoder_packet key_flag=" << ((packet->flags & AV_PKT_FLAG_KEY) != 0);
                    tokenObservation->append(out);
                    encodeLog(MediaGraphDiagnosticLevel::State, out.str());
                }
            }
        }

        auto buffer = FFmpegBufferFactory::wrapPacket(*std::pmr::new_delete_resource(), std::move(packet), MediaStreamKind::Video,
                                                    std::nullopt, std::nullopt, std::nullopt, encodedAt);
        if (!buffer) {
            return ::media::Result<bool>::failure(buffer.error());
        }
        const auto footprint = buffer.value()->payloadFootprintBytes();
        if (!footprint || *footprint == 0) {
            return ::media::Result<bool>::failure(
                ::media::ErrorInfo::notInitialized(
                    "VideoEncodeNode packet lacks an exact payload footprint"));
        }
        if (!m_firstPacketFootprintDiagnosticEmitted) {
            const AVPacket* wrapped = FFmpegPacketView::packet(buffer.value());
            std::ostringstream out;
            out << "first_packet_footprint bytes=" << *footprint
                << " wrapped_size=" << (wrapped ? wrapped->size : -1)
                << " wrapped_side_data_elems="
                << (wrapped ? wrapped->side_data_elems : -1);
            encodeLog(MediaGraphDiagnosticLevel::State, out.str());
            m_firstPacketFootprintDiagnosticEmitted = true;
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
        if (lineage) {
            std::optional<MediaCodecReceiveObservation> receiveObservation;
            if (receiveBegin && receiveEnd && *receiveBegin >= 0 && *receiveEnd >= *receiveBegin)
                receiveObservation = MediaCodecReceiveObservation{*receiveBegin, *receiveEnd, tokenObservation};
            auto canonical = MediaCanonicalAccessUnitBuffer::create(
                MediaRuntimeLineageAllocation{}, output, std::move(lineage), std::nullopt, {}, receiveObservation, decodeProgress);
            if (!canonical) return ::media::Result<bool>::failure(canonical.error());
            output = std::move(canonical).value();
        }
        auto emitStatus = emitOutput(context, "packet", output);
        if (!emitStatus) {
            if (emitStatus.error().code == ::media::ErrorCode::WouldBlock &&
                !m_lineageState->flushPending) {
                m_lineageState->receivePending = true;
            }
            return ::media::Result<bool>::failure(emitStatus.error());
        }
    }
}

::media::Status VideoEncodeNode::resetEncoder()
{
    if (!m_reopenRecipe || !hasCodecContext())
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "Video encoder reset requires its opened reset contract"));
    m_lineageState->encodedProgress.suspendForReset();
    m_lineageState->generationStartPending = true;
    m_lineageState->firstGenerationPacketPending = true;
    switch (m_reopenRecipe->generationReset) {
    case MediaVideoEncoderGenerationReset::Flush:
        m_codecApi->flushBuffers(codecContext());
        if (auto status = m_lineageState->encodedProgress.resumeAfterReset(); !status) return status;
        m_lineageState->codecUsedSinceReset = false;
        return ::media::Status::success();
    case MediaVideoEncoderGenerationReset::Reopen:
        return reopenEncoder();
    case MediaVideoEncoderGenerationReset::Unknown:
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Video encoder reset contract is unknown"));
    }
    return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
        "Video encoder reset contract is invalid"));
}

::media::Status VideoEncodeNode::reopenEncoder()
{
    if (!m_reopenRecipe || !m_openedReadback || !hasCodecContext())
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "Video encoder reopen requires its original opened contract"));
    const auto* implementation = codecContext()->codec;
    ::media::ffmpeg::BufferRefPtr retiredFrames;
    // This witness is only for the private pool created by the original
    // resolver builder; shared input pools are not reclaimed by this node.
    if (m_reopenRecipe->ownsHardwareFramesPool) {
        if (!codecContext()->hw_frames_ctx) return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("Encoder lost its privately prepared frame pool"));
        retiredFrames.reset(av_buffer_ref(codecContext()->hw_frames_ctx));
        if (!retiredFrames) return ::media::Status::failure(
            ::media::ErrorInfo::allocationFailed("Retired encoder frame pool reference"));
    }
    m_lineageState->resetCodecBinding();
    // Keep the original preparation reservation across the serial replacement.
    // Never hold two codec instances/pools against one reservation.
    if (auto status = releaseExclusiveCodecContext(); !status) return status;
    if (retiredFrames && av_buffer_get_ref_count(retiredFrames.get()) != 1)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Retired video encoder frame pool still has outstanding owners"));
    retiredFrames.reset();
    auto opened = CodecResolverEncoderContextBuilder::build({m_reopenRecipe->frameInput,
        &m_reopenRecipe->options, m_reopenRecipe->hardwareDevice.get(),
        m_reopenRecipe->preparationLineage});
    if (!opened) return ::media::Status::failure(opened.error());
    auto readback = MediaVideoEncoderReadback::capture(*opened.value().context);
    if (!readback) return ::media::Status::failure(readback.error());
    if (opened.value().context->codec != implementation || readback.value() != *m_openedReadback)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Reopened video encoder differs from its published prepared configuration"));
    opened.value().context.get_deleter().storageOwner = m_preparationStorageOwner;
    auto owner = FFmpegBufferFactory::wrapCodecContext(
        std::move(opened).value().context, m_preparedCompletion);
    if (!owner) return ::media::Status::failure(owner.error());
    if (!tryBindCodecContext(owner.value())) return ::media::Status::failure(
        ::media::ErrorInfo::internalError("Reopened video encoder has no codec context"));
    m_lineageState->bindCodec(owner.value(), codecContext());
    const auto* metadata = static_cast<const FFmpegCodecContextBuffer*>(owner.value().get());
    const auto propagation = !m_copyOpaqueLineage ? MediaVideoLineagePropagation::Unknown
        : *m_copyOpaqueLineage ? MediaVideoLineagePropagation::CodecCopyOpaque
                             : MediaVideoLineagePropagation::SubmissionOrder;
    if (auto status = m_lineageState->encodedProgress.bind(
            metadata->preparedEncoder() ? &*metadata->preparedEncoder() : nullptr,
            *codecContext(), propagation); !status) return status;
    return ::media::Status::success();
}

::media::Result<MediaNodeProcessResult> VideoEncodeNode::continueFlush(
    MediaGraphExecutionContext& context)
{
    if (!m_lineageState->flushSent) {
        const int sendRet = m_codecApi->sendFrame(codecContext(), nullptr);
        if (sendRet == 0 || sendRet == AVERROR_EOF) {
            m_lineageState->codecUsedSinceReset = true;
            m_lineageState->flushSent = true;
        } else if (sendRet != AVERROR(EAGAIN)) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                FFmpegGraphError::fromCode(sendRet, "avcodec_send_frame(video flush)"));
        }
    }
    auto drainResult = receivePackets(context);
    if (!drainResult) {
        return processProgress(::media::Status::failure(drainResult.error()));
    }
    if (!drainResult.value()) {
        if (m_lineageState->flushSent)
            return ::media::Result<MediaNodeProcessResult>::failure(::media::ErrorInfo::invalidArgument(
                "Video encoder returned EAGAIN after accepting drain instead of EOF"));
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
    }
    const auto endedGeneration = mediaEndGeneration(m_lineageState->flushBuffer);
    if (!endedGeneration) return ::media::Result<MediaNodeProcessResult>::failure(endedGeneration.error());
    if (!m_lineageState->flushIsEof) {
        if (auto status = resetEncoder(); !status)
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
    }

    if (m_lineageRegistry) {
        for (const auto generation : m_lineageState->lineageGenerations) {
            auto finished = m_lineageRegistry->finishGeneration(generation);
            if (!finished) return processProgress(std::move(finished));
        }
        m_lineageState->lineageGenerations.clear();
    }

    if (endedGeneration.value()) {
        encodeLog(MediaGraphDiagnosticLevel::State,
            "generation_drained generation=" + std::to_string(*endedGeneration.value()) +
            " received_eof=1 reset=" +
            (m_reopenRecipe->generationReset == MediaVideoEncoderGenerationReset::Reopen ? "reopen" : "flush"));
    }

    const bool eof = m_lineageState->flushIsEof;
    MediaBufferRef terminal = std::move(m_lineageState->flushBuffer);
    m_lineageState->flushPending = false;
    m_lineageState->flushIsEof = false;
    m_lineageState->flushSent = false;
    if (eof) {
        m_lineageState->terminals.markEof("frame");
        m_lineageState->eofEmitted = true;
    }
    if (auto freshness = m_lineageState->authorizeRetainedControl(terminal);
        !freshness) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            freshness.error());
    }
    auto emitStatus = emitOutput(context, "packet", terminal);
    return eof ? processFinished(std::move(emitStatus))
               : processProgress(std::move(emitStatus));
}

::media::Status VideoEncodeNode::drainEncoderForStop()
{
    const auto failure = [](int code, const char* operation) noexcept {
        try { return FFmpegGraphError::statusFromCode(code, operation); }
        catch (...) { return ::media::Status::failure(
            mediaCleanupError(::media::ErrorCode::FFmpegFailure, operation, code)); }
    };
    const int sendRet = m_codecApi->sendFrame(codecContext(), nullptr);
    if (sendRet == 0 || sendRet == AVERROR_EOF) m_lineageState->codecUsedSinceReset = true;
    if (sendRet < 0 && sendRet != AVERROR_EOF) {
        return failure(sendRet, "avcodec_send_frame(video stop)");
    }

    for (;;) {
        auto packet = ::media::ffmpeg::makePacket();
        if (!packet) {
            return ::media::Status::failure(
                mediaCleanupError(::media::ErrorCode::AllocationFailed, "VideoEncodeNode stop failed: av_packet_alloc returned null", 0));
        }
        const int ret = m_codecApi->receivePacket(codecContext(), packet.get());
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            return ::media::Status::success();
        }
        if (ret < 0) {
            return failure(ret, "avcodec_receive_packet(video stop)");
        }
    }
}

} // namespace media::ffmpeg::graph
