#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "media_transcode/Result.h"

#include <mutex>

namespace media::display {

// Release after replacement or detachment, before releasing the scanout lease.
class DrmPrimeFramebuffer final {
public:
    DrmPrimeFramebuffer() = default;
    DrmPrimeFramebuffer(const DrmPrimeFramebuffer&) = delete;
    DrmPrimeFramebuffer& operator=(const DrmPrimeFramebuffer&) = delete;
    ~DrmPrimeFramebuffer();

    Status importLinear(int kmsFd, std::mutex& imports, const AVFrame& source, unsigned plannedFourcc);
    Status release();
    unsigned id() const noexcept { return m_id; }

private:
    int m_fd = -1;
    unsigned m_id = 0;
    ffmpeg::FramePtr m_frame;
};
} // namespace media::display
