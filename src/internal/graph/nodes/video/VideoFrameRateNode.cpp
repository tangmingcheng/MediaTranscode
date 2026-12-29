#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/nodes/video/VideoFrameRateNode.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/nodes/MediaRequiredNodeOptions.h"
#include "internal/graph/runtime/ffmpeg/FFmpegBufferFactory.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"
#include "internal/graph/sync/MediaCanonicalVideoFrameBuffer.h"
#include "internal/graph/sync/lineage/MediaVideoLineageDerivation.h"

extern "C" {
#include <libavutil/avutil.h>
#include <libavutil/mathematics.h>
}

#include <charconv>
#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <string>

namespace media::ffmpeg::graph {
namespace {

bool rationalKnown(AVRational rational) noexcept
{
    return rational.num > 0 && rational.den > 0;
}

AVRational toAVRational(MediaRational rational) noexcept
{
    return AVRational{ rational.num, rational.den };
}

MediaRational toMediaRational(AVRational rational) noexcept
{
    return MediaRational{ rational.num, rational.den };
}

::media::Result<std::optional<int>> parseIntOption(const MediaNodeOptions* options, const std::string& key)
{
    if (!options) {
        return ::media::Result<std::optional<int>>::success(std::nullopt);
    }

    const std::string value = options->value(key);
    if (value.empty()) {
        return ::media::Result<std::optional<int>>::success(std::nullopt);
    }

    int parsed = 0;
    const char* begin = value.data();
    const char* end = value.data() + value.size();
    const auto result = std::from_chars(begin, end, parsed);
    if (result.ec != std::errc{} || result.ptr != end) {
        return ::media::Result<std::optional<int>>::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode invalid integer option: " + key));
    }

    return ::media::Result<std::optional<int>>::success(parsed);
}

std::uint64_t absoluteDistance(std::int64_t left, std::int64_t right) noexcept
{
    const auto a = static_cast<std::uint64_t>(left);
    const auto b = static_cast<std::uint64_t>(right);
    return left >= right ? a - b : b - a;
}

std::string rationalText(AVRational rational)
{
    if (!rationalKnown(rational)) {
        return "disabled";
    }
    return std::to_string(rational.num) + "/" + std::to_string(rational.den);
}

void frameRateLog(MediaGraphDiagnosticLevel level, const std::string& message)
{
    mediaGraphDiagnosticLog(level,
                            MediaGraphDiagnosticPhase::RuntimeNode,
                            std::string("video_framerate.") + message);
}

} // namespace

VideoFrameRateNode::VideoFrameRateNode(MediaNodeId nodeId)
    : FFmpegNodeRuntime(nodeId, staticKind(), "VideoFrameRateNode")
    , m_state(std::make_shared<MediaVideoFrameRateState>(false, std::nullopt))
{
}

VideoFrameRateNode::VideoFrameRateNode(
    MediaNodeId nodeId,
    std::shared_ptr<MediaVideoFrameRateState> state)
    : FFmpegNodeRuntime(nodeId, staticKind(), "VideoFrameRateNode")
    , m_state(std::move(state))
    , m_exposesGenerationPurgeTarget(true)
{
}

MediaNodeKind VideoFrameRateNode::staticKind() noexcept
{
    return MediaNodeKind::VideoFrameRate;
}

std::string_view VideoFrameRateNode::generationPurgeIdentity() noexcept
{
    return "video_frame_rate";
}

std::shared_ptr<MediaAvGenerationPurgeTarget>
VideoFrameRateNode::generationPurgeTarget() const noexcept
{
    return m_exposesGenerationPurgeTarget ? m_state : nullptr;
}

bool VideoFrameRateNode::pendingOutputIsCurrent(const MediaBufferRef& buffer) const noexcept
{
    const auto lineage = FFmpegFrameView::canonicalLineage(buffer);
    return m_state->pendingOutputIsCurrent(
        buffer, lineage ? std::optional<std::uint64_t>(lineage->generation)
                        : std::nullopt);
}

::media::Status VideoFrameRateNode::start(MediaGraphExecutionContext& context)
{
    auto guard = m_state->lock();
    resetRuntimeState();
    if (const auto& grid = m_state->displayGrid()) {
        m_gridGroup = context.findAvSyncGroup(MediaAvSyncGroupKey(grid->outputIdentity));
        if (!m_gridGroup || m_gridGroup->plan().video.gapPolicy != MediaVideoGapPolicy::SealGridAtAudioRelease)
            return ::media::Status::failure(::media::ErrorInfo::notInitialized(
                "Video display grid lacks its planned synchronization group"));
    }
    return FFmpegNodeRuntime::start(context);
}

::media::Status VideoFrameRateNode::stop(MediaGraphExecutionContext& context)
{
    auto guard = m_state->lock();
    auto status = FFmpegNodeRuntime::stop(context);
    resetRuntimeState();
    return status;
}

void VideoFrameRateNode::abort(MediaGraphExecutionContext& context) noexcept
{
    auto guard = m_state->lock();
    FFmpegNodeRuntime::abort(context);
    resetRuntimeState();
}

void VideoFrameRateNode::resetRuntimeState() noexcept
{
    m_gridGroup.reset();
    m_state->resetLifecycle();
    m_firstInputDiagnosticEmitted = false;
    m_firstOutputDiagnosticEmitted = false;
}

::media::Result<MediaNodeProcessResult> VideoFrameRateNode::process(MediaGraphExecutionContext& context)
{
    auto stateGuard = m_state->lock();
    return FFmpegNodeRuntime::process(context);
}

::media::Result<MediaNodeProcessResult> VideoFrameRateNode::onProcess(MediaGraphExecutionContext& context)
{
    auto stateGuard = m_state->lock();
    auto& state = m_state->data();
    if (state.terminalPending) {
        return continueTerminal(context);
    }
    const bool hadPendingOutput = !state.pendingFrames.empty();
    auto pendingDrain = drainPending(context);
    if (!pendingDrain) return processProgress(std::move(pendingDrain));
    if (hadPendingOutput) return processProgress();
    if (state.generationDrained) return processWaiting();
    if (state.terminals.finished()) {
        return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
    }

    auto input = tryPopFirstInputOptional(context);
    if (!input) {
        return ::media::Result<MediaNodeProcessResult>::failure(input.error());
    }
    if (!input.value()) {
        MediaChannel* frameInput = context.findInputChannel(nodeId(), "frame");
        if (frameInput && frameInput->drained()) {
            state.terminals.markClosed("frame");
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
        }
        const bool hadPendingFrames = !state.pendingFrames.empty();
        auto drainStatus = drainPending(context);
        if (!drainStatus) {
            return ::media::Result<MediaNodeProcessResult>::failure(drainStatus.error());
        }
        return ::media::Result<MediaNodeProcessResult>::success(
            hadPendingFrames ? MediaNodeProcessResult::progress() : MediaNodeProcessResult::waiting());
    }

    MediaBufferRef buffer = *input.value();
    if (!m_firstInputDiagnosticEmitted) {
        frameRateLog(MediaGraphDiagnosticLevel::State,
                     "trace stage=first_input " +
                         mediaGraphDiagnosticDescribeBuffer(buffer));
        m_firstInputDiagnosticEmitted = true;
    }
    auto generationEnd = mediaEndGeneration(buffer);
    if (!generationEnd) return processProgress(::media::Status::failure(generationEnd.error()));
    if (buffer->isEof() || buffer->isFlush() || generationEnd.value()) {
        if (generationEnd.value()) {
            if (!m_state->synchronized()) return processProgress(::media::Status::failure(
                ::media::ErrorInfo::invalidArgument("Video frame-rate generation end requires a synchronized purge owner")));
            auto disposition = m_state->admitGenerationEnd(buffer);
            if (!disposition) return processProgress(::media::Status::failure(disposition.error()));
            if (disposition.value() == MediaVideoLineageGenerationDisposition::DropStale)
                return processProgress();
        }
        const bool eof = buffer->isEof();
        if (eof && state.eofEmitted) {
            return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::finished());
        }
        state.flushed = true;
        state.terminalBuffer = buffer;
        state.terminalPending = true;
        state.terminalIsEof = eof;
        return continueTerminal(context);
    }

    const auto display = FFmpegFrameView::displayLineage(buffer);
    const auto generation = FFmpegFrameView::generation(buffer);
    if ((display && !display->accessUnit) || m_state->displayGrid().has_value() != static_cast<bool>(display) ||
        (m_state->requiresLineage() && (!generation || (!display && !FFmpegFrameView::canonicalLineage(buffer)))))
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode input differs from its planned frame product"));
    if (generation && m_state->requiresLineage()) {
        auto activation = m_state->activateGeneration(*generation);
        if (!activation) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                activation.error());
        }
        if (activation.value() ==
            MediaVideoFrameRateGenerationDisposition::DropStale) {
            return processProgress();
        }
    }

    if (!state.initialized) {
        auto initStatus = initializeFromFirstFrame(context, buffer);
        if (!initStatus) {
            return ::media::Result<MediaNodeProcessResult>::failure(initStatus.error());
        }
    }

    auto sendStatus = sendFrame(context, buffer);
    if (!sendStatus) {
        return ::media::Result<MediaNodeProcessResult>::failure(sendStatus.error());
    }


    auto drainStatus = drainPending(context);
    if (!drainStatus) {
        return ::media::Result<MediaNodeProcessResult>::failure(drainStatus.error());
    }
    return ::media::Result<MediaNodeProcessResult>::success(MediaNodeProcessResult::progress());
}


::media::Result<MediaNodeProcessResult> VideoFrameRateNode::continueTerminal(
    MediaGraphExecutionContext& context)
{
    auto drainStatus = drainPending(context);
    if (!drainStatus) return processProgress(std::move(drainStatus));
    auto& state = m_state->data();
    const bool eof = state.terminalIsEof;
    MediaBufferRef terminal = std::move(state.terminalBuffer);
    auto generationEnd = mediaEndGeneration(terminal);
    if (!generationEnd) return processProgress(::media::Status::failure(generationEnd.error()));
    state.generationDrained = generationEnd.value().has_value();
    state.terminalPending = false;
    state.terminalIsEof = false;
    if (eof) {
        state.terminals.markEof("frame");
        state.eofEmitted = true;
    }
    if (auto freshness = m_state->authorizeRetainedControl(terminal);
        !freshness) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            freshness.error());
    }
    auto broadcastStatus = broadcastControlToAllOutputs(context, terminal);
    return eof ? processFinished(std::move(broadcastStatus))
               : processProgress(std::move(broadcastStatus));
}

::media::Status VideoFrameRateNode::initializeFromFirstFrame(MediaGraphExecutionContext& context,
                                                             const MediaBufferRef& buffer)
{
    auto& state = m_state->data();
    const MediaRational inputTimeBase = buffer ? buffer->timeDescriptor().timeBase : MediaRational{};
    if (!inputTimeBase.isKnown()) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode requires input frame time_base"));
    }

    const MediaNodeOptions* options = nodeOptions(context);
    auto boundedGap = requiredBoolNodeOption(options, "VideoFrameRateNode",
        "video.framerate.bound_duplication_gap");
    if (!boundedGap) return ::media::Status::failure(boundedGap.error());
    if (boundedGap.value()) {
        auto numerator = requiredPositiveIntNodeOption(options, "VideoFrameRateNode",
            "video.framerate.maximum_duplication_gap_num");
        auto denominator = requiredPositiveIntNodeOption(options, "VideoFrameRateNode",
            "video.framerate.maximum_duplication_gap_den");
        if (!numerator) return ::media::Status::failure(numerator.error());
        if (!denominator) return ::media::Status::failure(denominator.error());
        if (numerator.value() <= 0 || denominator.value() <= 0) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "VideoFrameRateNode requires positive planned duplication gap"));
        }
        state.maximumDuplicationGap = AVRational{
            numerator.value(), denominator.value()};
    }
    auto fpsNumOption = parseIntOption(options, MediaTranscodeOptionKey::VideoFpsNum);
    if (!fpsNumOption) {
        return ::media::Status::failure(fpsNumOption.error());
    }
    auto fpsDenOption = parseIntOption(options, MediaTranscodeOptionKey::VideoFpsDen);
    if (!fpsDenOption) {
        return ::media::Status::failure(fpsDenOption.error());
    }

    if (const auto& grid = m_state->displayGrid()) {
        if (!state.maximumDuplicationGap || !fpsNumOption.value() || *fpsNumOption.value() <= 0 ||
            !fpsDenOption.value() || *fpsDenOption.value() <= 0 || inputTimeBase.num <= 0 ||
            static_cast<std::int64_t>(inputTimeBase.num) * grid->inputClockRate != inputTimeBase.den)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Video display grid requires the planned source clock, target rate and gap"));
    }
    const int fpsNum = fpsNumOption.value().value_or(0);
    const int fpsDen = fpsDenOption.value().value_or(1);
    if (fpsNum < 0 || fpsDen <= 0) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode target fps is invalid"));
    }

    state.inputTimeBase = toAVRational(inputTimeBase);
    state.targetFramePeriod = fpsNum > 0 ? AVRational{ fpsDen, fpsNum } : AVRational{ 0, 1 };
    state.initialized = true;

    std::ostringstream out;
    out << "initialize input_tb=" << rationalText(state.inputTimeBase)
        << " target_fps=" << (fpsNum > 0 ? std::to_string(fpsNum) + "/" + std::to_string(fpsDen) : std::string("passthrough"))
        << " mode=" << (enabled() ? "control" : "passthrough");
    frameRateLog(MediaGraphDiagnosticLevel::State, out.str());
    return ::media::Status::success();
}

::media::Status VideoFrameRateNode::sendFrame(MediaGraphExecutionContext&, const MediaBufferRef& buffer)
{
    auto& state = m_state->data();
    if (!state.initialized) {
        return ::media::Status::failure(
            ::media::ErrorInfo::notInitialized("VideoFrameRateNode is not initialized"));
    }

    if (state.flushed) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode received frame after flush"));
    }

    const AVFrame* frame = FFmpegFrameView::frame(buffer);
    if (!frame) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode expected frame buffer"));
    }

    if (frame->pts == AV_NOPTS_VALUE) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode requires frame pts"));
    }

    if (!enabled()) {
        auto lineage = FFmpegFrameView::canonicalLineage(buffer);
        state.pendingFrames.push_back(
            {buffer, lineage ? lineage->generation : 0});
        return ::media::Status::success();
    }

    const int64_t currentPts = frame->pts;
    const auto display = FFmpegFrameView::displayLineage(buffer);
    if (display && (display->decodedPresentation != currentPts ||
        buffer->timeDescriptor().timeBase != toMediaRational(state.inputTimeBase)))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Video display point does not match its decoded PTS and time base"));
    if (!state.started) {
        state.started = true;
        state.startPts = currentPts;
        state.nextOutputIndex = 0;
    } else if (currentPts < state.lastInputPts) {
        std::ostringstream out;
        out << "VideoFrameRateNode input pts moved backwards current=" << currentPts
            << " last=" << state.lastInputPts;
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(out.str()));
    }

    std::optional<int64_t> currentOutputIndex;
    if (state.maximumDuplicationGap) {
        if (state.startPts < 0 && currentPts > std::numeric_limits<int64_t>::max() + state.startPts)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "VideoFrameRateNode input span exceeds the output grid"));
        // Round capture time once in the negotiated output time base (FFmpeg fps round=near).
        // Adjacent pictures straddling a tick retain the same session-wide origin.
        const auto index = av_rescale_q(currentPts - state.startPts,
                                        state.inputTimeBase, state.targetFramePeriod);
        if (index < 0) return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "VideoFrameRateNode output grid index overflow"));
        currentOutputIndex = index;
    }
    if (display && display->firstAfterRecovery) {
        if (!currentOutputIndex)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Video recovery requires a planned grid index"));
        // A decoder flush retires every old reference, even for a short hole.
        // Keep the epoch's original lattice; never stretch across that hole.
        state.lastInputFrame = {};
        state.nextOutputIndex = (std::max)(state.nextOutputIndex, *currentOutputIndex);
        frameRateLog(MediaGraphDiagnosticLevel::State,
            "recovery state=first_display current_pts=" + std::to_string(currentPts) +
            " output_index=" + std::to_string(state.nextOutputIndex));
    } else if (currentOutputIndex && state.lastInputPts != AV_NOPTS_VALUE) {
        const auto maximumGap = av_rescale_q_rnd(1, *state.maximumDuplicationGap,
            state.inputTimeBase, AV_ROUND_UP);
        if (maximumGap <= 0) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "VideoFrameRateNode duplication gap cannot be represented"));
        }
        if (state.lastInputPts <= std::numeric_limits<int64_t>::max() - maximumGap &&
            currentPts > state.lastInputPts + maximumGap &&
            *currentOutputIndex > state.nextOutputIndex) {
            // Skip missing grid positions without synthesizing historical pictures.
            state.nextOutputIndex = *currentOutputIndex;
            state.lastInputFrame = {};
            frameRateLog(MediaGraphDiagnosticLevel::State,
                "recovery state=skip_missing_interval current_pts=" +
                std::to_string(currentPts) + " previous_pts=" +
                std::to_string(state.lastInputPts));
        }
    }
    const auto pendingBefore = state.pendingFrames.size();
    while (true) {
        auto target = targetPtsForIndex(state.nextOutputIndex);
        if (!target) return ::media::Status::failure(target.error());
        const int64_t targetPts = target.value();
        if (currentOutputIndex ? state.nextOutputIndex > *currentOutputIndex : targetPts > currentPts) {
            break;
        }

        const AVFrame* sourceFrame = chooseSourceFrameForTarget(frame, currentPts, targetPts);
        const MediaBufferRef& sourceBuffer = sourceFrame == frame
            ? buffer : state.lastInputFrame.buffer;
        auto queueStatus = queueFrameReference(sourceBuffer, targetPts);
        if (!queueStatus) {
            return queueStatus;
        }

        if (state.nextOutputIndex == std::numeric_limits<int64_t>::max()) {
            return ::media::Status::failure(
                ::media::ErrorInfo::invalidArgument(
                    "VideoFrameRateNode output index overflow"));
        }
        ++state.nextOutputIndex;
    }

    auto rememberStatus = rememberLastInputFrame(buffer);
    if (!rememberStatus) {
        return rememberStatus;
    }

    auto decision = mediaGraphDiagnosticSample(MediaGraphDiagnosticLevel::Flow,
                                               "video_framerate.send_frame");
    if (decision.shouldLog) {
        std::ostringstream out;
        out << "send_frame seq=" << decision.sequence
            << " input_pts=" << currentPts
            << " queued=" << (state.pendingFrames.size() - pendingBefore)
            << " next_index=" << state.nextOutputIndex;
        frameRateLog(MediaGraphDiagnosticLevel::Flow, out.str());
    }

    return ::media::Status::success();
}

::media::Status VideoFrameRateNode::drainPending(MediaGraphExecutionContext& context)
{
    auto& state = m_state->data();
    while (!state.pendingFrames.empty()) {
        const MediaBufferRef pendingFrame = state.pendingFrames.front().buffer;
        auto emitStatus = emitOutput(context, "frame", pendingFrame);
        if (!emitStatus) {
            if (retainsPendingOutput(pendingFrame)) {
                state.pendingFrames.pop_front();
            }
            return emitStatus;
        }
        if (!m_firstOutputDiagnosticEmitted) {
            frameRateLog(MediaGraphDiagnosticLevel::State,
                         "trace stage=first_output " +
                             mediaGraphDiagnosticDescribeBuffer(pendingFrame));
            m_firstOutputDiagnosticEmitted = true;
        }
        state.pendingFrames.pop_front();
    }

    return ::media::Status::success();
}

::media::Status VideoFrameRateNode::queueFrameReference(
    const MediaBufferRef& sourceBuffer, int64_t outputPts)
{
    auto& state = m_state->data();
    const AVFrame* sourceFrame = FFmpegFrameView::frame(sourceBuffer);
    if (!sourceFrame) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode source frame is null"));
    }

    if (state.lastOutputPts != AV_NOPTS_VALUE && outputPts <= state.lastOutputPts) {
        return ::media::Status::success();
    }

    const auto& grid = m_state->displayGrid();
    const auto display = FFmpegFrameView::displayLineage(sourceBuffer);
    const auto lineage = FFmpegFrameView::canonicalLineage(sourceBuffer);
    if (grid.has_value() != static_cast<bool>(display))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Frame-rate history lost its planned display identity"));
    if (grid && state.pendingFrames.size() >= grid->maximumPendingFrames)
        return ::media::Status::failure(::media::ErrorInfo::allocationFailed(
            "Video display grid exceeded its planned pending output slots"));

    auto cloned = FFmpegBufferFactory::cloneFrame(
        sourceBuffer, MediaStreamKind::Video);
    if (!cloned) {
        return ::media::Status::failure(cloned.error());
    }

    AVFrame* outputFrame = FFmpegFrameView::writableFrame(cloned.value());
    if (!outputFrame) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode cloned frame is invalid"));
    }

    outputFrame->pts = outputPts;
    std::optional<std::int64_t> next;
    if (grid) {
        if (state.nextOutputIndex == (std::numeric_limits<std::int64_t>::max)())
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Video display index overflow"));
        auto boundary = targetPtsForIndex(state.nextOutputIndex + 1);
        if (!boundary) return ::media::Status::failure(boundary.error());
        if (boundary.value() <= outputPts)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Video display interval cannot be represented in the source time base"));
        next = boundary.value();
        outputFrame->duration = *next - outputPts;
        outputFrame->pkt_dts = AV_NOPTS_VALUE;
    } else {
        outputFrame->duration = targetFrameDuration();
    }

    MediaTimeDescriptor timeDescriptor;
    timeDescriptor.timeBase = toMediaRational(state.inputTimeBase);
    timeDescriptor.frameRate = enabled() ? MediaRational{ state.targetFramePeriod.den, state.targetFramePeriod.num }
                                         : MediaRational{};
    cloned.value()->setTimeDescriptor(timeDescriptor);
    cloned.value()->setTimestamps(outputFrame->pts, outputFrame->pkt_dts, outputFrame->duration);
    MediaBufferRef output = cloned.value();
    if (display || lineage) {
        std::optional<MediaVideoPresentationProgress> progress;
        auto derived = display
            ? deriveMediaVideoLineage(*display, outputPts, *next, timeDescriptor.timeBase,
                state.previousEnd, grid->outputIdentity,
                MediaOutputAccessUnitSequence(static_cast<std::uint64_t>(state.nextOutputIndex) + 1),
                {0, 0, sourceFrame->width, sourceFrame->height})
            : deriveMediaVideoLineage(*lineage, sourceFrame->pts, outputPts,
                outputFrame->duration, timeDescriptor.timeBase);
        if (!derived) return ::media::Status::failure(derived.error());
        if (display) {
            const auto& interval = *derived.value();
            auto end = interval.presentation.checkedAdd(interval.duration);
            if (!end) return ::media::Status::failure(end.error());
            auto sample = mediaGraphDiagnosticSample(MediaGraphDiagnosticLevel::Flow,
                "video_framerate.display_interval");
            if (sample.shouldLog) {
                std::ostringstream out;
                out << "display_interval generation=" << interval.generation
                    << " index=" << state.nextOutputIndex
                    << " sr_anchor=" << display->accessUnit->projection.tickAnchor
                    << " start_ns=" << interval.presentation.nanoseconds()
                    << " end_ns=" << end.value().nanoseconds();
                if (state.previousEnd) out << " previous_end_ns=" << state.previousEnd->presentation.nanoseconds();
                frameRateLog(MediaGraphDiagnosticLevel::Flow, out.str());
            }
            // deriveMediaVideoLineage checks this boundary against every
            // successor, including the first grid point after a recovery.
            state.previousEnd = MediaVideoGridBoundary{*next, end.value()};
            auto admitted = m_gridGroup->admitVideoGridPoint(interval, display->accessUnit->identity.sourceSequence);
            if (!admitted) return ::media::Status::failure(admitted.error());
            if (!admitted.value()) return ::media::Status::success();
            progress = MediaVideoPresentationProgress{end.value()};
        }
        auto canonical = MediaCanonicalVideoFrameBuffer::create(
            output, std::move(derived).value(), progress);
        if (!canonical) return ::media::Status::failure(canonical.error());
        output = std::move(canonical).value();
    }
    state.pendingFrames.push_back(
        {std::move(output), display ? display->accessUnit->generation : lineage ? lineage->generation : 0});
    state.lastOutputPts = outputPts;
    return ::media::Status::success();
}

::media::Result<int64_t> VideoFrameRateNode::targetPtsForIndex(
    int64_t index) const noexcept
{
    const auto& state = m_state->data();
    if (index < 0) {
        return ::media::Result<int64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoFrameRateNode output index is negative"));
    }
    const int64_t offset = av_rescale_q(
        index, state.targetFramePeriod, state.inputTimeBase);
    if (offset < 0 ||
        (offset > 0 && state.startPts >
            std::numeric_limits<int64_t>::max() - offset)) {
        return ::media::Result<int64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoFrameRateNode target pts overflow"));
    }
    return ::media::Result<int64_t>::success(state.startPts + offset);
}

int64_t VideoFrameRateNode::targetFrameDuration() const noexcept
{
    if (!enabled()) {
        return 0;
    }
    const auto& state = m_state->data();
    return av_rescale_q(1, state.targetFramePeriod, state.inputTimeBase);
}

bool VideoFrameRateNode::enabled() const noexcept
{
    return rationalKnown(m_state->data().targetFramePeriod);
}

const AVFrame* VideoFrameRateNode::chooseSourceFrameForTarget(const AVFrame* frame, int64_t currentPts, int64_t targetPts) const noexcept
{
    const auto& state = m_state->data();
    const AVFrame* previousFrame = FFmpegFrameView::frame(
        state.lastInputFrame.buffer);
    if (!previousFrame || state.lastInputPts == AV_NOPTS_VALUE) {
        return frame;
    }

    const auto previousDistance = absoluteDistance(targetPts, state.lastInputPts);
    const auto currentDistance = absoluteDistance(currentPts, targetPts);
    return previousDistance <= currentDistance ? previousFrame : frame;
}

::media::Status VideoFrameRateNode::rememberLastInputFrame(const MediaBufferRef& buffer)
{
    auto& state = m_state->data();
    const AVFrame* frame = FFmpegFrameView::frame(buffer);
    if (!frame) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("VideoFrameRateNode expected frame buffer for history"));
    }

    if (const auto display = FFmpegFrameView::displayLineage(buffer)) {
        // All outputs get independent AVFrame references. The one immutable
        // history slot retains the original display evidence and payload credit.
        state.lastInputFrame = {buffer, display->accessUnit->generation};
        state.lastInputPts = frame->pts;
        return ::media::Status::success();
    }
    auto cloned = FFmpegBufferFactory::cloneFrame(buffer, MediaStreamKind::Video);
    if (!cloned) {
        return ::media::Status::failure(cloned.error());
    }

    MediaBufferRef remembered = cloned.value();
    if (auto lineage = FFmpegFrameView::canonicalLineage(buffer)) {
        auto canonical = MediaCanonicalVideoFrameBuffer::create(remembered, std::move(lineage), std::nullopt);
        if (!canonical) return ::media::Status::failure(canonical.error());
        remembered = std::move(canonical).value();
    }
    auto lineage = FFmpegFrameView::canonicalLineage(buffer);
    state.lastInputFrame = {
        std::move(remembered), lineage ? lineage->generation : 0};
    state.lastInputPts = frame->pts;
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
