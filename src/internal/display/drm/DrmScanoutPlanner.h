#pragma once

#include "DrmConnectorSnapshot.h"
#include "internal/graph/model/MediaPresentationWait.h"
#include "media_transcode/Result.h"

#include <array>
#include <span>

namespace media::display {
struct DrmScanoutFailure {
    ErrorInfo error;
    ffmpeg::graph::MediaPresentationWait wait;
};

struct DrmModeActivation {
    unsigned connector;
    drmModeModeInfo mode;
    unsigned connectorCrtc;
    unsigned crtcMode;
    unsigned crtcActive;
};

struct DrmPlaneField {
    unsigned property;
    std::uint64_t value;
};

struct DrmPlanePlacement {
    unsigned crtc;
    unsigned plane;
    unsigned sourceWidth;
    unsigned sourceHeight;
    unsigned format;
    unsigned framebuffer;
    unsigned planeCrtc;
    std::array<DrmPlaneField, 8> geometry;
    // Present only for a previously unbound connector and an idle CRTC.
    std::optional<DrmModeActivation> activation;
};

class DrmScanoutPlanner final {
public:
    using Plan = Result<DrmPlanePlacement, DrmScanoutFailure>;
    static Plan plan(int fd, const DrmConnectorSnapshot& port, int width, int height,
                     unsigned format, std::span<const DrmPlanePlacement> reserved);
};
} // namespace media::display
