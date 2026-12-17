#include "internal/graph/runtime/capture/V4l2CaptureBuffers.h"

#ifdef __linux__
#include <array>
#include <cerrno>
#include <new>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

namespace media::ffmpeg::graph {

V4l2CaptureBuffers::V4l2CaptureBuffers(std::unique_ptr<V4l2CaptureDevice> session)
    : m_session(std::move(session))
{
}

V4l2CaptureBuffers::~V4l2CaptureBuffers()
{
    stopStreaming();
    m_session.reset();
    for (const auto& slot : m_slots) {
        for (const Plane& plane : slot) {
            if (plane.dmaFd >= 0) ::close(plane.dmaFd);
            ::munmap(plane.address, plane.length);
        }
    }
}

Result<std::unique_ptr<V4l2CaptureBuffers>> V4l2CaptureBuffers::prepare(
    std::unique_ptr<V4l2CaptureDevice> session, std::uint32_t requestedCount)
{
    using Prepared = Result<std::unique_ptr<V4l2CaptureBuffers>>;
    if (!session || !requestedCount) {
        return Prepared::failure(ErrorInfo::invalidArgument("V4L2 buffers require a session and a planned count"));
    }
    v4l2_requestbuffers request{};
    request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    request.memory = V4L2_MEMORY_MMAP;
    request.count = requestedCount;
    if (::ioctl(session->descriptor(), VIDIOC_REQBUFS, &request) < 0) {
        const int error = errno;
        return Prepared::failure(ErrorInfo::ioFailure("V4L2 VIDIOC_REQBUFS", error));
    }
    if (request.count != requestedCount)
        return Prepared::failure(ErrorInfo::allocationFailed(
            "V4L2 allocated " + std::to_string(request.count) +
            " capture buffers, planned " + std::to_string(requestedCount)));

    try {
        auto buffers = std::unique_ptr<V4l2CaptureBuffers>(new V4l2CaptureBuffers(std::move(session)));
        buffers->m_slots.resize(request.count);
        for (std::uint32_t i = 0; i < request.count; ++i) {
            auto mapped = buffers->mapSlot(i);
            if (!mapped) return Prepared::failure(mapped.error());
        }
        return Prepared::success(std::move(buffers));
    } catch (const std::bad_alloc&) {
        return Prepared::failure(ErrorInfo::allocationFailed("cannot allocate V4L2 capture buffer descriptors"));
    }
}

Result<void> V4l2CaptureBuffers::exportDmaBuffers()
{
    if (m_streaming) return Result<void>::failure(ErrorInfo::invalidArgument("export buffers before STREAMON"));
    for (std::uint32_t i = 0; i < m_slots.size(); ++i) {
        auto& slot = m_slots[i];
        for (std::uint32_t p = 0; p < slot.size(); ++p) {
            if (slot[p].dmaFd >= 0) continue;
            v4l2_exportbuffer request{};
            request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
            request.index = i;
            request.plane = p;
            request.flags = O_CLOEXEC | O_RDONLY;
            if (::ioctl(m_session->descriptor(), VIDIOC_EXPBUF, &request) < 0) {
                const int error = errno;
                return Result<void>::failure(ErrorInfo::ioFailure("V4L2 VIDIOC_EXPBUF", error));
            }
            slot[p].dmaFd = request.fd;
        }
    }
    return Result<void>::success();
}

V4l2CaptureBuffers::StopResult V4l2CaptureBuffers::stopStreaming() noexcept
{
    std::lock_guard lock(m_queueMutex);
    m_stopRequested = true;
    // returnSlot shares this lock and cannot queue again after stopRequested.
    const int returnError = m_returnError.load();
    if (!m_streaming) return {returnError, 0};
    auto type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    int result;
    do {
        result = ::ioctl(m_session->descriptor(), VIDIOC_STREAMOFF, &type);
    } while (result < 0 && errno == EINTR);
    if (result < 0) return {returnError, errno};
    m_streaming = false;
    return {returnError, 0};
}

void V4l2CaptureBuffers::returnSlot(std::uint32_t index) noexcept
{
    std::lock_guard lock(m_queueMutex);
    m_leasedSlots.fetch_sub(1, std::memory_order_relaxed);
    if (m_stopRequested) return;
    if (const int error = queueSlot(index)) {
        int previous = 0;
        m_returnError.compare_exchange_strong(previous, error);
    }
}

int V4l2CaptureBuffers::queueSlot(std::uint32_t index) noexcept
{
    std::array<v4l2_plane, VIDEO_MAX_PLANES> planes{};
    v4l2_buffer buffer{};
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    buffer.memory = V4L2_MEMORY_MMAP;
    buffer.index = index;
    buffer.m.planes = planes.data();
    buffer.length = static_cast<std::uint32_t>(m_slots[index].size());
    for (std::size_t i = 0; i < buffer.length; ++i) {
        planes[i].length = static_cast<std::uint32_t>(m_slots[index][i].length);
    }
    if (::ioctl(m_session->descriptor(), VIDIOC_QBUF, &buffer) < 0) {
        const int error = errno;
        return error;
    }
    return 0;
}

Result<std::shared_ptr<V4l2CaptureBuffers>> V4l2CaptureBuffers::start(
    std::unique_ptr<V4l2CaptureBuffers> prepared)
{
    using Started = Result<std::shared_ptr<V4l2CaptureBuffers>>;
    if (!prepared || prepared->m_streaming) {
        return Started::failure(ErrorInfo::invalidArgument("V4L2 startup requires a prepared, idle pool"));
    }
    auto source = prepared->m_session->checkSourceEvents();
    if (!source) return Started::failure(source.error());
    for (std::uint32_t i = 0; i < prepared->count(); ++i) {
        const int error = prepared->queueSlot(i);
        if (error) return Started::failure(ErrorInfo::ioFailure("V4L2 VIDIOC_QBUF", error));
    }
    auto type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (::ioctl(prepared->m_session->descriptor(), VIDIOC_STREAMON, &type) < 0) {
        const int error = errno;
        return Started::failure(ErrorInfo::ioFailure("V4L2 VIDIOC_STREAMON", error));
    }
    prepared->m_streaming = true;
    return Started::success(std::move(prepared));
}

Result<void> V4l2CaptureBuffers::mapSlot(std::uint32_t index)
{
    const auto& layout = m_session->layout();
    std::array<v4l2_plane, VIDEO_MAX_PLANES> planes{};
    v4l2_buffer buffer{};
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    buffer.memory = V4L2_MEMORY_MMAP;
    buffer.index = index;
    buffer.m.planes = planes.data();
    buffer.length = planes.size();
    if (::ioctl(m_session->descriptor(), VIDIOC_QUERYBUF, &buffer) < 0) {
        const int error = errno;
        return Result<void>::failure(ErrorInfo::ioFailure("V4L2 VIDIOC_QUERYBUF", error));
    }
    if (buffer.length != layout.num_planes) {
        return Result<void>::failure(ErrorInfo::ioFailure("V4L2 buffer plane count differs from capture layout"));
    }
    auto& slot = m_slots[index];
    slot.reserve(buffer.length);
    for (std::size_t i = 0; i < buffer.length; ++i) {
        const auto& plane = planes[i];
        if (plane.length < layout.plane_fmt[i].sizeimage) {
            return Result<void>::failure(ErrorInfo::ioFailure("V4L2 buffer plane is smaller than negotiated image"));
        }
        void* mapped = ::mmap(nullptr, plane.length, PROT_READ | PROT_WRITE, MAP_SHARED,
                              m_session->descriptor(), plane.m.mem_offset);
        if (mapped == MAP_FAILED) {
            const int error = errno;
            return Result<void>::failure(ErrorInfo::ioFailure("V4L2 capture buffer mmap", error));
        }
        slot.push_back({mapped, plane.length});
    }
    return Result<void>::success();
}

} // namespace media::ffmpeg::graph
#endif
