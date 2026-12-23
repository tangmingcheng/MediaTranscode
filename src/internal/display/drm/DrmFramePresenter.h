#pragma once

#include "DrmPlaneCommit.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"

namespace media::display {

// Lives on the display worker. The caller owns the private atomic KMS fd
// and the reservation of an initially unbound plane for this lifetime.
class DrmFramePresenter final {
public:
    DrmFramePresenter(int fd, DrmPlanePlacement placement, unsigned fourcc)
        : m_fd(fd), m_placement(placement), m_fourcc(fourcc), m_commit(fd, placement) {}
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
    const int m_fd;
    const DrmPlanePlacement m_placement;
    const unsigned m_fourcc;
    DrmPlaneCommit m_commit;
    Slot m_first;
    Slot m_second;
    Slot* m_active = nullptr;
    bool m_checked = false;
};
} // namespace media::display
