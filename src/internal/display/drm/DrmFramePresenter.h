#pragma once

#include "DrmPlaneCommit.h"
#include "DrmScanoutLease.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"

namespace media::display {

// The display worker owns both slots. Its route outlives all framebuffer references.
class DrmFramePresenter final {
public:
    explicit DrmFramePresenter(std::unique_ptr<DrmScanoutLease> route)
        : m_route(std::move(route)), m_commit(m_route->fd(), m_route->placement()) {}
    DrmFramePresenter(const DrmFramePresenter&) = delete;
    DrmFramePresenter& operator=(const DrmFramePresenter&) = delete;
    ~DrmFramePresenter() noexcept;

    DrmCommitStatus present(const ffmpeg::graph::MediaBufferRef& buffer);
    Status stop();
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
    Slot m_first;
    Slot m_second;
    Slot* m_active = nullptr;
};
} // namespace media::display
