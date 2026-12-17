#pragma once

#include "internal/graph/runtime/buffer/MediaBuffer.h"
#include "internal/graph/runtime/capture/MediaCaptureInput.h"

namespace media::ffmpeg::graph {

class MediaPreparedCaptureBuffer final : public MediaBuffer {
public:
    explicit MediaPreparedCaptureBuffer(std::unique_ptr<MediaCaptureInput> input)
        : m_input(std::move(input)) {}

    MediaBufferType type() const noexcept override { return MediaBufferType::CaptureInput; }
    const MediaCaptureInputFacts* facts() const noexcept {
        return m_input ? &m_input->facts() : nullptr;
    }
    Result<std::unique_ptr<MediaCaptureInput>> takeSession() {
        using Session = Result<std::unique_ptr<MediaCaptureInput>>;
        if (!m_input) return Session::failure(ErrorInfo::notInitialized("capture session already transferred"));
        return Session::success(std::move(m_input));
    }

private:
    std::unique_ptr<MediaCaptureInput> m_input;
};

} // namespace media::ffmpeg::graph
