#pragma once

#include "internal/graph/nodes/FFmpegNodeRuntime.h"
#include "internal/graph/diagnostics/MediaPresentationLatency.h"
#include "internal/graph/model/MediaPresentationWait.h"
#include "internal/graph/model/MediaPresentationReceipt.h"
#include "internal/graph/sync/MediaOwnerThreadGenerationPurge.h"
#include <atomic>

namespace media::ffmpeg::graph {

class MediaAvSyncGroupRuntime;
class MediaAvStartupVideoPreparationState;

class VideoPresentationTarget {
public:
    enum class Reset { Flush, Stop };
    virtual ~VideoPresentationTarget() = default;
    enum class Refresh { Idle, Frame };
    virtual Status refresh(Refresh reason) = 0;
    virtual Status submit(const MediaBufferRef& buffer, MediaPresentationReceipt& receipt) = 0;
    virtual MediaPresentationWait waitReason() const noexcept = 0;
    virtual Status clear(Reset reason) = 0;
};

class VideoPresentationNode final : public FFmpegNodeRuntime {
public:
    VideoPresentationNode(MediaNodeId id, std::string portId, std::unique_ptr<VideoPresentationTarget> target);
    const std::string& portId() const noexcept { return m_portId; }
    void reportLatency(std::string_view stage) const noexcept { m_latency.report(m_portId, stage); }
    Status bindSourceGroup(std::shared_ptr<MediaAvSyncGroupRuntime> group,
        std::shared_ptr<MediaAvStartupVideoPreparationState> preparation);
    std::shared_ptr<MediaAvGenerationPurgeTarget> generationPurgeTarget() const noexcept { return m_purge; }
    Result<MediaNodeProcessResult> process(MediaGraphExecutionContext& context) override;
    Status start(MediaGraphExecutionContext& context) override;
    Status stop(MediaGraphExecutionContext& context) override;
    void abort(MediaGraphExecutionContext& context) noexcept override;
    std::uint64_t presented() const noexcept { return m_presented.load(); }

    std::uint64_t skipped() const noexcept { return m_skipped.load(); }
    std::uint64_t skippedWaiting() const noexcept { return m_skippedWaiting.load(); }
    std::uint64_t generationDrops() const noexcept { return m_generationDrops.load(); }
    std::uint64_t generationPurges() const noexcept { return m_generationPurges.load(); }
    void requestRefresh() noexcept;
    MediaPresentationWait waitReason() const noexcept { return m_wait.load(); }

protected:
    Result<MediaNodeProcessResult> onProcess(MediaGraphExecutionContext& context) override;

private:
    Result<bool> acceptGeneration(std::uint64_t generation) const;
    Result<bool> discardExpiredFrame(const MediaBufferRef& buffer, std::uint64_t generation);
    Status flushTarget();
    Status refreshTarget(VideoPresentationTarget::Refresh reason);
    std::uint64_t m_idleProbeFailures{};

    const std::string m_portId;
    MediaPresentationLatency m_latency;
    bool m_observing{};
    std::unique_ptr<VideoPresentationTarget> m_target;
    std::shared_ptr<MediaAvSyncGroupRuntime> m_group;
    std::shared_ptr<MediaAvStartupVideoPreparationState> m_preparation;
    std::shared_ptr<MediaOwnerThreadGenerationPurge> m_purge;
    std::uint64_t m_minimumGeneration{};
    bool m_bindingFrozen{};
    std::atomic<std::uint64_t> m_generationDrops{0};
    std::atomic<std::uint64_t> m_generationPurges{0};
    std::atomic<std::uint64_t> m_presented{0};
    std::atomic<std::uint64_t> m_skipped{0};
    std::atomic<std::uint64_t> m_skippedWaiting{0};
    std::shared_ptr<MediaNodeWakeup> m_ownerWakeup;
    std::atomic<bool> m_refresh{false};
    std::atomic<MediaPresentationWait> m_wait{MediaPresentationWait::None};
    bool m_formatPending = false;
};
} // namespace media::ffmpeg::graph
