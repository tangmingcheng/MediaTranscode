#pragma once

#ifdef __linux__
#include "internal/graph/runtime/capture/RkHdmiVideoProbe.h"

#include <memory>
#include <optional>
#include <string>

namespace media::ffmpeg::graph {

class RkHdmiCaptureSession final {
public:
    static Result<std::unique_ptr<RkHdmiCaptureSession>> open(const std::string& devicePath);
    RkHdmiCaptureSession(const RkHdmiCaptureSession&) = delete;
    RkHdmiCaptureSession& operator=(const RkHdmiCaptureSession&) = delete;
    ~RkHdmiCaptureSession();

    int descriptor() const noexcept { return m_descriptor; }
    const RkHdmiVideoSignal& video() const noexcept { return m_video; }
    std::optional<int> audioRate() const noexcept { return m_audioRate; }
    Result<void> checkSourceEvents() const;

private:
    RkHdmiCaptureSession() = default;
    int m_descriptor = -1;
    RkHdmiVideoSignal m_video{};
    std::optional<int> m_audioRate;
};

} // namespace media::ffmpeg::graph
#endif
