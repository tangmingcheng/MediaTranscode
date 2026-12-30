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
                           std::atomic_bool* recoveryRequest = nullptr,
                           std::optional<std::int64_t> idrPts = std::nullopt);
private:
    struct Subscription final {
        std::shared_ptr<MediaRuntimeBranch> branch;
        MediaEdgeId edge;
        std::shared_ptr<MediaChannel> channel;
        MediaBranchStartGate gate;
        bool awaitingRandomAccess;
        ::media::ErrorInfo replicaAllocationFailure;
        bool awaitingControl = false;
        bool underPressure = false;
        bool requestedRecovery = false;
        std::uint64_t beforeSubscription = 0;
        std::uint64_t inactive = 0;
        std::uint64_t waitingForAccess = 0;
        std::uint64_t blocked = 0;
        std::uint64_t accepted = 0;
    };
    MediaChannelPushResult deliver(Subscription& subscription, MediaBufferRef buffer,
                 MediaBranchPublicationBoundary boundary);
    MediaNodeProcessResult controlResultLocked();

    std::uint64_t m_mediaOffered = 0;
    bool m_eofPublished = false;
    MediaBufferRef m_pendingControl;
    std::shared_ptr<MediaNodeWakeup> m_controlWakeup;
    std::mutex m_mutex;
    std::vector<Subscription> m_subscriptions;
};

} // namespace media::ffmpeg::graph
