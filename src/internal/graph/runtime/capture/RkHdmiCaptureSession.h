#pragma once

#ifdef __linux__
#include "internal/graph/runtime/capture/RkHdmiVideoProbe.h"

#include "internal/graph/runtime/capture/V4l2CaptureDevice.h"

#include <memory>
#include <optional>
#include <string>

namespace media::ffmpeg::graph {

class RkHdmiCaptureSession final : public V4l2CaptureDevice {
public:
    static Result<std::unique_ptr<RkHdmiCaptureSession>> open(const std::string& devicePath);
    RkHdmiCaptureSession(const RkHdmiCaptureSession&) = delete;
    RkHdmiCaptureSession& operator=(const RkHdmiCaptureSession&) = delete;
    ~RkHdmiCaptureSession() override;

    int descriptor() const noexcept override { return m_descriptor; }
    const v4l2_pix_format_mplane& layout() const noexcept override { return m_video.layout; }
    const RkHdmiVideoSignal& video() const noexcept { return m_video; }
    std::optional<int> audioRate() const noexcept { return m_audioRate; }
    Result<void> checkSourceEvents() const override;

private:
    RkHdmiCaptureSession() = default;
    int m_descriptor = -1;
    RkHdmiVideoSignal m_video{};
    std::optional<int> m_audioRate;
};

} // namespace media::ffmpeg::graph
#endif
