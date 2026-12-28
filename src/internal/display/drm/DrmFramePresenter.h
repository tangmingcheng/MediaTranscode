#pragma once

#include "DrmScanoutLease.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"

namespace media::display {

// The display worker owns both slots. Its route outlives all framebuffer references.
class DrmFramePresenter final {
public:
    DrmFramePresenter(const DrmScanoutLease& route, unsigned fourcc)
        : m_route(route), m_placement(route.placement()), m_fourcc(fourcc), m_commit(route.fd(), m_placement) {}
    DrmFramePresenter(const DrmFramePresenter&) = delete;
    DrmFramePresenter& operator=(const DrmFramePresenter&) = delete;
    ~DrmFramePresenter();

    Status prepare(const ffmpeg::graph::MediaBufferRef& buffer);
    Status present(const ffmpeg::graph::MediaBufferRef& buffer);
    Status stop();

private:
    struct Slot {
        ffmpeg::graph::MediaBufferRef owner;
        DrmPrimeFramebuffer framebuffer;
        Status retire();
    };
    Status import(Slot& slot, const ffmpeg::graph::MediaBufferRef& buffer);
    const DrmScanoutLease& m_route;
    const DrmPlanePlacement m_placement;
    const unsigned m_fourcc;
    DrmPlaneCommit m_commit;
    Slot m_first;
    Slot m_second;
    Slot* m_active = nullptr;
    bool m_checked = false;
};
} // namespace media::display
