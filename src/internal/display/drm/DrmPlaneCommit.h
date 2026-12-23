#pragma once

#include "DrmPrimeFramebuffer.h"

namespace media::display {

struct DrmPlanePlacement {
    unsigned crtc;
    unsigned plane;
    unsigned sourceWidth;
    unsigned sourceHeight;
    unsigned x;
    unsigned y;
    unsigned width;
    unsigned height;
};

// A single full-source layer on an already active CRTC. No mode changes.
// Only the display worker may issue blocking commits. The previous frame
// must remain pinned until present() or detach() succeeds.
class DrmPlaneCommit final {
public:
    DrmPlaneCommit(int fd, DrmPlanePlacement placement)
        : m_fd(fd), m_placement(placement) {}
    Status check(const DrmPrimeFramebuffer& frame) const;
    Status present(const DrmPrimeFramebuffer& frame) const;
    Status detach() const;
private:
    Status submit(unsigned fb, unsigned flags) const;
    int m_fd;
    DrmPlanePlacement m_placement;
};
} // namespace media::display
