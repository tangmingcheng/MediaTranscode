#pragma once

#include "internal/graph/core/MediaEdge.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "internal/graph/runtime/channel/MediaChannelBinding.h"
#include "internal/graph/runtime/channel/MediaChannelId.h"
#include "internal/graph/runtime/channel/MediaChannelMetrics.h"
#include "internal/graph/runtime/queue/MediaQueue.h"
#include "media_transcode/Result.h"

#include <memory>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>

namespace media::ffmpeg::graph {

class MediaNodeWakeup;
class MediaAtomicOutputTransaction;
class MediaReservedOutputTransaction;
struct MediaChannelAtomicOutputTestAccess;

struct MediaChannelPushResult final {
    MediaQueuePushOutcome outcome;
    std::size_t capacity;
    std::size_t queued;
};

class MediaChannel final {
public:
    MediaChannel(MediaChannelId id, const MediaEdge& edge);

    MediaChannel(const MediaChannel&) = delete;
    MediaChannel& operator=(const MediaChannel&) = delete;

    MediaChannelId id() const noexcept;
    MediaEdgeId edgeId() const noexcept;
    const MediaChannelBinding& binding() const noexcept;

    ::media::Status push(MediaBufferRef buffer);
    MediaChannelPushResult pushOutcome(MediaBufferRef buffer);
    ::media::Status pop(MediaBufferRef& out);
    bool tryPop(MediaBufferRef& out);
    struct Prefix {
        std::size_t size;
        std::uint64_t popped, cleared, dropped;
    };
    Prefix readablePrefix() const;
    ::media::Result<MediaBufferRef> peek(Prefix prefix, std::size_t offset) const;

    // Revoke new producers now; expose exactly one terminal after all accepted
    // and already-authorized media. The terminal owns no media payload credit.
    ::media::Status closeWithTerminal(MediaBufferRef terminal);
    void close();
    void abort();
    void clear();

    bool closed() const;
    bool drained() const;
    bool aborted() const;
    std::size_t size() const;
    std::size_t capacity() const;

    const MediaEdgePolicy& policy() const noexcept;
    const MediaFormatDescriptor& formatDescriptor() const noexcept;
    const MediaTimeDescriptor& timeDescriptor() const noexcept;
    const MediaHardwareDescriptor& hardwareDescriptor() const noexcept;
    const MediaChannelMetrics& metrics() const noexcept;
    void setConsumerWakeup(std::shared_ptr<MediaNodeWakeup> wakeup) noexcept;
    void setProducerWakeup(std::shared_ptr<MediaNodeWakeup> wakeup) noexcept;

private:
    friend class MediaAtomicOutputTransaction;
    friend class MediaReservedOutputTransaction;
    friend struct MediaChannelAtomicOutputTestAccess;

    MediaQueuePushOutcome pushOutcomeLocked(
        MediaBufferRef buffer,
        bool publishAccepted = true);
    MediaQueuePushOutcome pushReservedOutcomeLocked(MediaBufferRef buffer);
    void publishAcceptedMutation() noexcept;
    void publishReservedCapacityMutation() noexcept;
    void finalizeDeferredCloseLocked() noexcept;
    bool popTerminalLocked(MediaBufferRef& out) noexcept;
    void signalMutationWaiters() noexcept;
    void refreshQueueMetrics() noexcept;
    bool hardByteLimitEnabled() const noexcept;
    std::optional<std::uint64_t> payloadBytesForBudget(
        const MediaBufferRef& buffer) const noexcept;
    bool wouldExceedByteBudget(std::uint64_t payloadBytes) const noexcept;
    void accountAcceptedPayload(std::uint64_t payloadBytes) noexcept;
    void accountPoppedPayload(const MediaBufferRef& buffer) noexcept;

private:
    MediaChannelId m_id;
    MediaEdgeId m_edgeId;
    MediaChannelBinding m_binding;
    MediaEdgePolicy m_policy;
    MediaFormatDescriptor m_format;
    MediaTimeDescriptor m_time;
    MediaHardwareDescriptor m_hardware;
    std::unique_ptr<MediaQueue> m_queue;
    MediaChannelMetrics m_metrics;
    std::shared_ptr<MediaNodeWakeup> m_consumerWakeup;
    std::shared_ptr<MediaNodeWakeup> m_producerWakeup;
    mutable std::mutex m_mutationMutex;
    std::condition_variable m_mutationChanged;
    std::atomic_uint64_t m_mutationSequence{0};
    std::atomic_uint64_t m_externalBlockedPushes{0};
    std::atomic_size_t m_externalBlockedProducers{0};
    std::atomic_size_t m_externalBlockedConsumers{0};
    std::atomic_size_t m_externalLifecycleMutations{0};
    std::size_t m_reservedCapacity = 0;
    std::size_t m_authorizedCapacity = 0;
    std::uint64_t m_queuedPayloadBytes = 0;
    bool m_byteBudgetConfigurationValid = true;
    bool m_closeRequested = false;
    MediaBufferRef m_terminal;
};

} // namespace media::ffmpeg::graph
