#pragma once

#ifdef __linux__
#include "internal/graph/runtime/capture/V4l2CaptureDevice.h"

#include <array>
#include <atomic>
#include <span>
#include <memory>
#include <mutex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace media::ffmpeg::graph {

class V4l2CaptureBuffers;

class V4l2CapturedFrame final {
public:
    V4l2CapturedFrame(const V4l2CapturedFrame&) = delete;
    V4l2CapturedFrame& operator=(const V4l2CapturedFrame&) = delete;
    ~V4l2CapturedFrame();

    std::span<const std::span<const std::byte>> planes() const noexcept {
        return {m_planes.data(), m_planeCount};
    }
    const v4l2_pix_format_mplane& layout() const noexcept;
    // Borrowed file descriptor remains valid through this frame lease.
    int dmaBufDescriptor(std::size_t plane) const;
    std::int64_t receivedAtNs() const noexcept { return m_receivedAtNs; }
    timeval timestamp() const noexcept { return m_timestamp; }
    std::uint32_t flags() const noexcept { return m_flags; }
    std::uint32_t sequence() const noexcept { return m_sequence; }

private:
    friend class V4l2CaptureBuffers;
    V4l2CapturedFrame() = default;
    std::shared_ptr<V4l2CaptureBuffers> m_owner;
    std::uint32_t m_index{};
    std::int64_t m_receivedAtNs{};
    timeval m_timestamp{};
    std::uint32_t m_flags{};
    std::uint32_t m_sequence{};
    std::array<std::span<const std::byte>, VIDEO_MAX_PLANES> m_planes{};
    std::size_t m_planeCount{};
};

class V4l2CaptureBuffers final : public std::enable_shared_from_this<V4l2CaptureBuffers> {
public:
    static Result<std::unique_ptr<V4l2CaptureBuffers>> prepare(
        std::unique_ptr<V4l2CaptureDevice> session, std::uint32_t requestedCount);
    V4l2CaptureBuffers(const V4l2CaptureBuffers&) = delete;
    V4l2CaptureBuffers& operator=(const V4l2CaptureBuffers&) = delete;
    ~V4l2CaptureBuffers();

    // Consumes the prepared pool; on any partial startup failure it is destroyed.
    static Result<std::shared_ptr<V4l2CaptureBuffers>> start(std::unique_ptr<V4l2CaptureBuffers> prepared);
    Result<std::unique_ptr<V4l2CapturedFrame>> dequeue();
    struct StopResult {
        int returnError{};
        int streamOffError{};
    };
    StopResult stopStreaming() noexcept;
    Result<void> exportDmaBuffers();
    std::uint32_t peakLeasedSlots() const noexcept { return m_peakLeasedSlots; }
    std::size_t count() const noexcept { return m_slots.size(); }

private:
    friend class V4l2CapturedFrame;
    struct Plane {
        void* address;
        std::size_t length;
        int dmaFd = -1;
    };

    explicit V4l2CaptureBuffers(std::unique_ptr<V4l2CaptureDevice> session);
    int queueSlot(std::uint32_t index) noexcept;
    Result<void> mapSlot(std::uint32_t index);

    void returnSlot(std::uint32_t index) noexcept;
    std::mutex m_queueMutex;
    std::atomic<int> m_returnError{};
    std::atomic<std::uint32_t> m_leasedSlots{};
    std::uint32_t m_peakLeasedSlots{};
    bool m_streaming = false;
    bool m_stopRequested = false;
    std::unique_ptr<V4l2CaptureDevice> m_session;
    std::vector<std::vector<Plane>> m_slots;
};

} // namespace media::ffmpeg::graph
#endif
