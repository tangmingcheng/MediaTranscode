#pragma once

#include "DrmPlaneCommit.h"
#include "DrmScanoutLease.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include <array>

namespace media::display {

// The display worker owns both slots. Its route outlives all framebuffer references.
class DrmFramePresenter final {
public:
    explicit DrmFramePresenter(std::unique_ptr<DrmScanoutLease> route)
        : m_route(std::move(route)), m_commit(m_route->fd(), m_route->placement()) {}
    DrmFramePresenter(const DrmFramePresenter&) = delete;
    DrmFramePresenter& operator=(const DrmFramePresenter&) = delete;
    ~DrmFramePresenter() noexcept;

    DrmCommitStatus present(const ffmpeg::graph::MediaBufferRef& buffer,
                            ffmpeg::graph::MediaPresentationReceipt& receipt);
    Status stop();
    static constexpr std::size_t retainedFrameSlots() noexcept
    {
        return std::tuple_size_v<decltype(m_slots)>;
    }
    bool active() const noexcept { return m_active != nullptr; }

private:
    struct Slot {
        ffmpeg::graph::MediaBufferRef owner;
        DrmPrimeFramebuffer framebuffer;
        Status retire();
    };
    Status import(Slot& slot, const ffmpeg::graph::MediaBufferRef& buffer);
    std::unique_ptr<DrmScanoutLease> m_route;
    DrmPlaneCommit m_commit;
    std::array<Slot, 2> m_slots; // Current scanout and pending replacement.
    Slot* m_active = nullptr;
};
} // namespace media::display
