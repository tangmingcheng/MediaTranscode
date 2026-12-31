#include "internal/graph/runtime/channel/MediaOutputBranchFanout.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include <algorithm>
#include <new>
#include <string>

namespace media::ffmpeg::graph {
::media::Status MediaOutputBranchFanout::subscribe(
    std::shared_ptr<MediaRuntimeBranch> branch, MediaEdgeId edge,
    MediaBranchStartGate gate)
{
    if (!branch || (gate != MediaBranchStartGate::Immediate &&
                    gate != MediaBranchStartGate::RandomAccessUnit)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "output subscription requires a branch and explicit start gate"));
    }
    const auto inputs = branch->inputEdges();
    if (std::find(inputs.begin(), inputs.end(), edge) == inputs.end()) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "output subscription requires a declared external edge"));
    }
    std::lock_guard lock(m_mutex);
    if (m_eofPublished) return ::media::Status::failure(::media::ErrorInfo::cancelled(
        "output distributor closed subscriptions at end of stream"));
    if (std::any_of(m_subscriptions.begin(), m_subscriptions.end(),
                   [&branch](const auto& subscription) {
                       return subscription.branch->id() == branch->id();
                   })) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "output branch is already subscribed"));
    }
    auto channel = branch->context().channels().retainByEdge(edge);
    if (!channel) return ::media::Status::failure(::media::ErrorInfo::notInitialized(
        "subscribed input channel is unavailable"));
    m_subscriptions.push_back({std::move(branch), edge, std::move(channel), gate,
                              gate == MediaBranchStartGate::RandomAccessUnit,
                              ::media::ErrorInfo::allocationFailed("Output branch replica allocation failed")});
    m_subscriptions.back().beforeSubscription = m_mediaOffered;
    return ::media::Status::success();
}

void MediaOutputBranchFanout::unsubscribe(std::uint64_t outputId)
{
    // Return only after any publication for this subscription has completed.
    std::lock_guard lock(m_mutex);
    std::erase_if(m_subscriptions, [outputId](const auto& subscription) {
        return subscription.branch->id() == outputId;
    });
    if (m_controlWakeup) m_controlWakeup->notify();
}

MediaChannelPushResult MediaOutputBranchFanout::deliver(
    Subscription& subscription, MediaBufferRef buffer, MediaBranchPublicationBoundary boundary)
{
    const auto publication = subscription.branch->tryPublish(subscription.edge, std::move(buffer));
    const bool control = boundary == MediaBranchPublicationBoundary::Control;
    subscription.awaitingControl = control && publication.outcome == MediaQueuePushOutcome::WouldBlock;
    const auto detail = [&] {
        return " output_id=" + std::to_string(subscription.branch->id()) +
            " edge=" + std::to_string(subscription.edge.value) +
            " capacity=" + std::to_string(publication.capacity) +
            " queued=" + std::to_string(publication.queued) +
            " offered=" + std::to_string(m_mediaOffered) +
            " before_subscription=" + std::to_string(subscription.beforeSubscription) +
            " inactive=" + std::to_string(subscription.inactive) +
            " waiting_for_access=" + std::to_string(subscription.waitingForAccess) +
            " blocked=" + std::to_string(subscription.blocked) +
            " accepted_media=" + std::to_string(subscription.accepted);
    };
    switch (publication.outcome) {
    case MediaQueuePushOutcome::WouldBlock:
        if (!control) ++subscription.blocked;
        if (!control && subscription.gate == MediaBranchStartGate::RandomAccessUnit)
            subscription.awaitingRandomAccess = true;
        if (!subscription.underPressure) {
            subscription.underPressure = true;
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeChannel,
                                    "fanout.pressure" + detail() + (control ? " control=pending" : " media=unaccepted"));
        }
        break;
    case MediaQueuePushOutcome::Accepted:
        if (boundary == MediaBranchPublicationBoundary::RandomAccessUnit)
            subscription.awaitingRandomAccess = false;
        if (!control) {
            ++subscription.accepted;
            if (subscription.underPressure || subscription.accepted == 1) {
                const auto event = subscription.underPressure ? "fanout.recovered" : "fanout.first_media";
                subscription.underPressure = false;
                mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeChannel,
                                        event + detail());
            }
        }
        break;
    case MediaQueuePushOutcome::Dropped:
        subscription.branch->fail(::media::ErrorInfo::wouldBlock(
            "output branch publication rejected" + detail() + " outcome=Dropped"));
        break;
    case MediaQueuePushOutcome::Aborted:
        subscription.branch->fail(::media::ErrorInfo::internalError(
            "output branch publication rejected" + detail() + " outcome=Aborted"));
        break;
    case MediaQueuePushOutcome::Closed:
        break;
    }
    return publication;
}

MediaNodeProcessResult MediaOutputBranchFanout::controlResultLocked()
{
    if (std::any_of(m_subscriptions.begin(), m_subscriptions.end(),
                    [](const auto& sub) { return sub.awaitingControl; }))
        return MediaNodeProcessResult::waiting();
    const bool eof = m_pendingControl->isEof();
    m_pendingControl.reset();
    m_controlWakeup.reset();
    return eof ? MediaNodeProcessResult::finished() : MediaNodeProcessResult::progress();
}

std::optional<MediaNodeProcessResult> MediaOutputBranchFanout::resumeControl()
{
    std::lock_guard lock(m_mutex);
    if (!m_pendingControl) return std::nullopt;
    for (auto& sub : m_subscriptions) {
        if (sub.awaitingControl)
            deliver(sub, m_pendingControl, MediaBranchPublicationBoundary::Control);
    }
    return controlResultLocked();
}

MediaOutputBranchFanout::ProcessResult MediaOutputBranchFanout::publish(
    const MediaBufferRef& source, MediaBranchPublicationBoundary boundary,
    ReplicaFactory replica, const std::shared_ptr<MediaNodeWakeup>& producerWakeup,
    std::atomic_bool* recoveryRequest, std::optional<std::int64_t> idrPts)
{
    if (!source || !replica || !producerWakeup ||
        (boundary != MediaBranchPublicationBoundary::Ordinary &&
         boundary != MediaBranchPublicationBoundary::RandomAccessUnit &&
         boundary != MediaBranchPublicationBoundary::Control)) return ProcessResult::failure(
        ::media::ErrorInfo::invalidArgument("fanout requires payload and replica contract"));
    std::lock_guard lock(m_mutex);
    if (m_pendingControl) return ProcessResult::failure(::media::ErrorInfo::internalError(
        "fanout cannot overtake a pending control"));
    const bool control = boundary == MediaBranchPublicationBoundary::Control;
    if (control && source->isEof()) m_eofPublished = true;
    if (!control) ++m_mediaOffered;
    for (auto& subscription : m_subscriptions) {
        if (subscription.branch->state() != MediaRuntimeBranchState::Running) {
            if (!control) ++subscription.inactive;
            continue;
        }
        if (source->isFlush() && subscription.gate == MediaBranchStartGate::RandomAccessUnit)
            subscription.awaitingRandomAccess = true;
        if (control) {
            deliver(subscription, source, boundary);
            continue;
        }
        if (subscription.awaitingRandomAccess && boundary == MediaBranchPublicationBoundary::Ordinary) {
            ++subscription.waitingForAccess;
            // Wait for the consumer to make room before asking the encoder.
            // Actual admission remains authoritative when the IDR arrives.
            if (recoveryRequest && subscription.underPressure && !subscription.requestedRecovery &&
                subscription.channel->size() < subscription.channel->capacity()) {
                recoveryRequest->store(true, std::memory_order_relaxed);
                subscription.requestedRecovery = true;
            }
            continue;
        }
        bool allocationFailed = false;
        auto copy = [&]() -> ::media::Result<MediaBufferRef> {
            try {
                return replica(source, boundary);
            } catch (const std::bad_alloc&) {
                // Prepared before publication so the exception path need not
                // allocate an error string. Other semantic exceptions propagate.
                allocationFailed = true;
                subscription.branch->fail(std::move(subscription.replicaAllocationFailure));
                return ::media::Result<MediaBufferRef>::success({});
            }
        }();
        if (allocationFailed) continue;
        if (!copy) { subscription.branch->fail(copy.error()); continue; }
        const bool alreadyUnderPressure = subscription.underPressure;
        const auto publication = deliver(subscription, std::move(copy).value(), boundary);
        if (boundary == MediaBranchPublicationBoundary::RandomAccessUnit) {
            subscription.requestedRecovery = false;
            if (idrPts && (alreadyUnderPressure || subscription.underPressure)) {
                mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeChannel,
                    "fanout.recovery_idr output_id=" + std::to_string(subscription.branch->id()) +
                    " pts=" + std::to_string(*idrPts) +
                    " accepted=" + std::to_string(publication.outcome == MediaQueuePushOutcome::Accepted) +
                    " queued=" + std::to_string(publication.queued) +
                    " capacity=" + std::to_string(publication.capacity));
            }
        }
    }
    if (control) {
        m_pendingControl = source;
        m_controlWakeup = producerWakeup;
        return ProcessResult::success(controlResultLocked());
    }
    return ProcessResult::success(MediaNodeProcessResult::progress());
}
} // namespace media::ffmpeg::graph
