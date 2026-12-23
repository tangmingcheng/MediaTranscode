#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "media_transcode/Result.h"

namespace media::display {

// One owner thread per private KMS file description. Release after replacement
// or detachment, before closing the owning KMS descriptor.
class DrmPrimeFramebuffer final {
public:
    DrmPrimeFramebuffer() = default;
    DrmPrimeFramebuffer(const DrmPrimeFramebuffer&) = delete;
    DrmPrimeFramebuffer& operator=(const DrmPrimeFramebuffer&) = delete;
    ~DrmPrimeFramebuffer();

    Status importLinear(int kmsFd, const AVFrame& source, unsigned plannedFourcc);
    Status release();
    unsigned id() const noexcept { return m_id; }

private:
    int m_fd = -1;
    unsigned m_id = 0;
    ffmpeg::FramePtr m_frame;
};
} // namespace media::display
