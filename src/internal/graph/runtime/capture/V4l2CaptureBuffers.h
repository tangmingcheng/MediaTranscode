#pragma once

#ifdef __linux__
#include "internal/graph/runtime/capture/V4l2CaptureDevice.h"

#include <memory>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace media::ffmpeg::graph {

class V4l2CaptureBuffers final {
public:
    static Result<std::unique_ptr<V4l2CaptureBuffers>> prepare(
        std::unique_ptr<V4l2CaptureDevice> session, std::uint32_t requestedCount);
    V4l2CaptureBuffers(const V4l2CaptureBuffers&) = delete;
    V4l2CaptureBuffers& operator=(const V4l2CaptureBuffers&) = delete;
    ~V4l2CaptureBuffers();

    // Consumes the prepared pool; on any partial startup failure it is destroyed.
    static Result<std::unique_ptr<V4l2CaptureBuffers>> start(std::unique_ptr<V4l2CaptureBuffers> prepared);
    std::size_t count() const noexcept { return m_slots.size(); }

private:
    struct Plane {
        void* address;
        std::size_t length;
    };

    explicit V4l2CaptureBuffers(std::unique_ptr<V4l2CaptureDevice> session);
    Result<void> queueSlot(std::uint32_t index);
    Result<void> mapSlot(std::uint32_t index);

    bool m_streaming = false;
    std::unique_ptr<V4l2CaptureDevice> m_session;
    std::vector<std::vector<Plane>> m_slots;
};

} // namespace media::ffmpeg::graph
#endif
