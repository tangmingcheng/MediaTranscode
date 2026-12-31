#include "VideoPresentationNode.h"
#include "internal/graph/time/MediaSteadyClock.h"
#include <utility>
#include <stdexcept>
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/threading/MediaNodeWakeup.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"
#include "internal/graph/sync/lineage/MediaVideoDisplayLineage.h"
#include "internal/graph/sync/startup/MediaAvStartupVideoPreparationState.h"

namespace media::ffmpeg::graph {

VideoPresentationNode::VideoPresentationNode(MediaNodeId id, std::string portId,
    std::unique_ptr<VideoPresentationTarget> target)
    : FFmpegNodeRuntime(id, MediaNodeKind::VideoPresentation, "VideoPresentationNode"),
      m_portId(std::move(portId)), m_target(std::move(target)) {}

Status VideoPresentationNode::bindSourceGroup(std::shared_ptr<MediaAvSyncGroupRuntime> group,
    std::shared_ptr<MediaAvStartupVideoPreparationState> preparation)
{
    if (!group || !preparation || preparation->snapshot().groupKey != group->key() ||
        m_bindingFrozen || m_group)
        return Status::failure(ErrorInfo::invalidArgument("Display requires one immutable source binding"));
    m_group = std::move(group);
    m_preparation = std::move(preparation);
    m_purge = std::make_shared<MediaOwnerThreadGenerationPurge>();
    return Status::success();
}

Status VideoPresentationNode::start(MediaGraphExecutionContext& context)
{
    if (!m_target || !context.findInputChannel(nodeId(), "frame"))
        return Status::failure(ErrorInfo::notInitialized("presentation requires a target and frame edge"));
    m_bindingFrozen = true;
    m_observing = context.diagnosticsEnabled();
    if (m_observing) m_latency.reset();
    m_ownerWakeup = context.sharedNodeWakeup(nodeId());
    if (m_purge) {
        if (auto started = m_purge->start(m_ownerWakeup); !started) return started;
    }
    m_minimumGeneration = 0;
    m_idleProbeFailures = 0;
    m_generationDrops = 0;
    m_generationPurges = 0;
    m_formatPending = context.findInputChannel(nodeId(), "format") != nullptr;
    m_wait = m_target->waitReason();
    m_presented = 0;
    m_skipped = 0;
    m_skippedWaiting = 0;
    return FFmpegNodeRuntime::start(context);
}

void VideoPresentationNode::requestRefresh() noexcept
{
    if (!m_refresh.exchange(true)) m_ownerWakeup->notify();
}

Status VideoPresentationNode::refreshTarget(VideoPresentationTarget::Refresh reason)
{
    const bool idle = reason == VideoPresentationTarget::Refresh::Idle;
    if (!m_refresh.exchange(false) && (idle || m_wait != MediaPresentationWait::Media))
        return Status::success();
    auto probe = [&]() -> Status {
        try {
            return m_target->refresh(reason);
        } catch (const std::runtime_error& error) {
            return Status::failure(ErrorInfo::hardwareUnavailable(error.what()));
        }
    };
    auto status = probe();
    m_wait = m_target->waitReason();
    if (!status && idle) {
        if (++m_idleProbeFailures == 1)
            mediaGraphDiagnosticLog(m_observing, MediaGraphDiagnosticPhase::RuntimeNode,
                "idle display probe failed port_id=" + m_portId + " error=" + status.error().describe());
        return Status::success();
    }
    if (status && m_idleProbeFailures) {
        mediaGraphDiagnosticLog(m_observing, MediaGraphDiagnosticPhase::RuntimeNode,
            "display probe recovered port_id=" + m_portId + " failures=" + std::to_string(m_idleProbeFailures));
        m_idleProbeFailures = 0;
    }
    return status;
}

Status VideoPresentationNode::flushTarget()
{
    auto status = m_target->clear(VideoPresentationTarget::Reset::Flush);
    m_wait = m_target->waitReason();
    m_refresh = true;
    return status;
}

Result<MediaNodeProcessResult> VideoPresentationNode::process(MediaGraphExecutionContext& context)
{
    if (m_purge) {
        if (const auto request = m_purge->pending()) {
            // Admission and clearing run on the sole display owner. Never hold the
            // source publication lock across driver I/O or acknowledge in-flight work.
            auto status = flushTarget();
            if (status) {
                m_minimumGeneration = request->nextGeneration;
                ++m_generationPurges;
            }
            auto completed = m_purge->complete(*request, status);
            return processProgress(completed ? status : completed);
        }
    }
    return FFmpegNodeRuntime::process(context);
}

Result<bool> VideoPresentationNode::acceptGeneration(std::uint64_t generation) const
{
    if (!generation) return Result<bool>::failure(ErrorInfo::invalidArgument(
        "Synchronized display requires frame generation evidence"));
    if (generation < m_minimumGeneration) return Result<bool>::success(false);
    auto authority = m_group->reserveGenerationArbitration();
    if (!authority) return Result<bool>::failure(authority.error());
    const auto& transition = authority.value().reacquisition();
    const auto preparation = m_preparation->snapshot();
    const auto& epoch = authority.value().epoch();
    if (transition.phase == MediaAvReacquisitionPhase::Inactive && !transition.transition &&
        !epoch.poisoned && !epoch.activation && !epoch.outputPermitted &&
        epoch.readiness == MediaAvGenerationReadiness::Acquiring && !epoch.completedTransitionSequence) {
        return Result<bool>::success(preparation.generation == generation && preparation.releaseIdentity &&
            (preparation.phase == MediaAvStartupVideoPreparationPhase::Feeding ||
             preparation.phase == MediaAvStartupVideoPreparationPhase::OutputReady));
    }
    auto disposition = classifyMediaAvGenerationEvidence(transition, epoch, generation);
    if (!disposition) return Result<bool>::failure(disposition.error());
    return Result<bool>::success(epoch.outputPermitted &&
        disposition.value() == MediaAvGenerationEvidenceDisposition::Target);
}

Result<bool> VideoPresentationNode::discardExpiredFrame(
    const MediaBufferRef& buffer, std::uint64_t generation)
{
    // The display branches before CFR. Only an already sealed point on
    // this playback timeline proves progress past a delayed decoder output.
    const auto sealed = m_group->sealedVideoThrough(generation);
    if (!sealed) return Result<bool>::success(false);
    const auto display = FFmpegFrameView::displayLineage(buffer);
    const auto& threshold = m_group->plan().video.dropThresholdNs;
    if (!display || !display->accessUnit || display->accessUnit->generation != generation || !threshold)
        return Result<bool>::failure(ErrorInfo::invalidArgument(
            "Sealed video presentation requires same-generation display timing and drop threshold"));
    if (display->presentation >= *sealed) return Result<bool>::success(false);
    auto lag = sealed->checkedSubtract(display->presentation);
    if (!lag) return Result<bool>::failure(lag.error());
    if (lag.value() < *threshold) return Result<bool>::success(false);
    if (m_observing) m_latency.observeSealedDrop(lag.value().nanoseconds());
    return Result<bool>::success(true);
}

Result<MediaNodeProcessResult> VideoPresentationNode::onProcess(MediaGraphExecutionContext& context)
{
    using Step = Result<MediaNodeProcessResult>;
    const std::string port = m_formatPending ? "format" : "frame";
    auto popped = tryPopInputOptional(context, port);
    if (!popped) return Step::failure(popped.error());
    if (!popped.value()) {
        if (context.findInputChannel(nodeId(), port)->drained())
            return processFinished(m_target->clear(VideoPresentationTarget::Reset::Stop));
        // A topology poll is not a frame and must not advance media progress.
        if (auto status = refreshTarget(VideoPresentationTarget::Refresh::Idle); !status) return Step::failure(status.error());
        return Step::success(MediaNodeProcessResult::waiting());
    }
    const auto& buffer = *popped.value();
    if (buffer->isEof()) return processFinished(m_target->clear(VideoPresentationTarget::Reset::Stop));
    auto generationEnd = mediaEndGeneration(buffer);
    if (!generationEnd) return Step::failure(generationEnd.error());
    if (buffer->isFlush()) return processProgress(flushTarget());
    if (!generationEnd.value()) {
        if (m_formatPending) {
            m_formatPending = false;
            return processProgress();
        }
        if (!FFmpegFrameView::isFrame(buffer))
            return Step::failure(ErrorInfo::invalidArgument("presentation received non-frame data"));
    }
    if (m_group) {
        const auto generation = generationEnd.value() ? generationEnd.value() : FFmpegFrameView::generation(buffer);
        if (!generation) return Step::failure(ErrorInfo::invalidArgument(
            "Synchronized display received an untagged frame"));
        auto accepted = acceptGeneration(*generation);
        if (!accepted) return Step::failure(accepted.error());
        if (!accepted.value() || m_purge->pending()) {
            if (!generationEnd.value()) ++m_generationDrops;
            return processProgress();
        }
        if (!generationEnd.value()) {
            auto discarded = discardExpiredFrame(buffer, *generation);
            if (!discarded) return Step::failure(discarded.error());
            if (discarded.value()) return processProgress();
        }
    }
    if (generationEnd.value()) return processProgress(flushTarget());
    MediaPresentationReceipt receipt;
    const auto atSink = mediaSteadyClockNowNs();
    if (auto status = refreshTarget(VideoPresentationTarget::Refresh::Frame); !status) return Step::failure(status.error());
    auto result = m_target->submit(buffer, receipt);
    if (m_observing) m_latency.observe(FFmpegFrameView::videoIngressNs(buffer), atSink, receipt);
    if (!result) return Step::failure(result.error());
    if (receipt.completed && !receipt.acceptedAtNs)
        return Step::failure(ErrorInfo::internalError("Display completion lacks platform acceptance"));
    m_wait = m_target->waitReason();
    if (receipt.completed) ++m_presented;
    else if (m_wait != MediaPresentationWait::None) ++m_skippedWaiting;
    else ++m_skipped;
    return processProgress();
}

Status VideoPresentationNode::stop(MediaGraphExecutionContext& context)
{
    if (m_purge) m_purge->stop();
    auto cleared = m_target ? m_target->clear(VideoPresentationTarget::Reset::Stop) : Status::success();
    if (std::exchange(m_observing, false)) reportLatency("stop");
    auto stopped = FFmpegNodeRuntime::stop(context);
    return cleared ? stopped : cleared;
}

void VideoPresentationNode::abort(MediaGraphExecutionContext& context) noexcept
{
    if (m_purge) m_purge->stop();
    if (std::exchange(m_observing, false)) reportLatency("abort");
    m_target.reset();
    FFmpegNodeRuntime::abort(context);
}
} // namespace media::ffmpeg::graph
