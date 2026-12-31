#pragma once

#include "DrmPrimeFramebuffer.h"
#include "internal/graph/model/MediaPresentationReceipt.h"
#include "DrmScanoutPlanner.h"

namespace media::display {

using DrmCommitStatus = Result<void, DrmScanoutFailure>;

// Blocking commits retire the previous frame. Only the first frame of an
// idle route may activate it, and only that route is disabled on detach.
class DrmPlaneCommit final {
public:
    DrmPlaneCommit(int fd, const DrmPlanePlacement& placement)
        : m_fd(fd), m_placement(placement) {}
    DrmCommitStatus present(const DrmPrimeFramebuffer& frame, bool first,
                            ffmpeg::graph::MediaPresentationReceipt& receipt) const;
    Status detach(const DrmPrimeFramebuffer& frame) const;
private:
    DrmCommitStatus submit(unsigned fb, bool changeRoute, ffmpeg::graph::MediaPresentationReceipt* receipt) const;
    int m_fd;
    const DrmPlanePlacement& m_placement;
};
} // namespace media::display
