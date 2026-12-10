#pragma once

#include "internal/graph/runtime/threading/MediaRuntimeBranch.h"
#include <atomic>
#include <mutex>
#include <vector>

namespace media::ffmpeg::graph {

enum class MediaBranchStartGate { Immediate, RandomAccessUnit };
enum class MediaBranchPublicationBoundary { Ordinary, RandomAccessUnit, Control };

// Common subscription ownership and publication boundary. Media nodes supply
// their header/reference replica operation and authoritative start boundaries.
class MediaOutputBranchFanout final {
public:
    using ReplicaFactory = ::media::Result<MediaBufferRef> (*)(
        const MediaBufferRef&, MediaBranchPublicationBoundary);
    ::media::Status subscribe(std::shared_ptr<MediaRuntimeBranch> branch,
                             MediaEdgeId edge, MediaBranchStartGate gate);
    void unsubscribe(std::uint64_t outputId);
    using ProcessResult = ::media::Result<MediaNodeProcessResult>;
    std::optional<MediaNodeProcessResult> resumeControl();
    ProcessResult publish(const MediaBufferRef& source,
                           MediaBranchPublicationBoundary boundary,
                           ReplicaFactory replica, const std::shared_ptr<MediaNodeWakeup>& producerWakeup,
                           std::atomic_bool* recoveryRequest = nullptr);
private:
    struct Subscription final {
        std::shared_ptr<MediaRuntimeBranch> branch;
        MediaEdgeId edge;
        MediaBranchStartGate gate;
        bool awaitingRandomAccess;
        ::media::ErrorInfo replicaAllocationFailure;
        bool awaitingControl = false;
        bool underPressure = false;
    };
    void deliver(Subscription& subscription, MediaBufferRef buffer,
                 MediaBranchPublicationBoundary boundary);
    MediaNodeProcessResult controlResultLocked();

    bool m_eofPublished = false;
    MediaBufferRef m_pendingControl;
    std::shared_ptr<MediaNodeWakeup> m_controlWakeup;
    std::mutex m_mutex;
    std::vector<Subscription> m_subscriptions;
};

} // namespace media::ffmpeg::graph
