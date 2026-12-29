#pragma once

#ifdef __linux__
#include "internal/graph/runtime/capture/AlsaCapturePcm.h"
#include "internal/graph/runtime/capture/RkHdmiVideoProbe.h"

#include "internal/graph/runtime/capture/V4l2CaptureDevice.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace media::ffmpeg::graph {

struct RkHdmiAudioSource {
    int sampleRate;
    std::unique_ptr<AlsaCapturePcm> pcm;
};

class RkHdmiCaptureSession final : public V4l2CaptureDevice {
public:
    static Result<std::unique_ptr<RkHdmiCaptureSession>> open(const std::string& devicePath);
    RkHdmiCaptureSession(const RkHdmiCaptureSession&) = delete;
    RkHdmiCaptureSession& operator=(const RkHdmiCaptureSession&) = delete;
    ~RkHdmiCaptureSession() override;

    int descriptor() const noexcept override { return m_descriptor; }
    const v4l2_pix_format_mplane& layout() const noexcept override { return m_video.layout; }
    const RkHdmiVideoSignal& video() const noexcept { return m_video; }
    std::optional<RkHdmiAudioSource> takeAudio() noexcept { return std::exchange(m_audio, std::nullopt); }
    Result<void> verifySignal(const RkHdmiProbeTrigger& trigger) const;
    Result<void> checkSourceEvents() const override;

private:
    RkHdmiCaptureSession() = default;
    int m_descriptor = -1;
    RkHdmiVideoSignal m_video{};
    std::optional<RkHdmiAudioSource> m_audio;
};

} // namespace media::ffmpeg::graph
#endif
