#include "internal/graph/runtime/capture/V4l2CaptureBuffers.h"

#ifdef __linux__
#include <array>
#include <cerrno>
#include <new>
#include <sys/ioctl.h>
#include <sys/mman.h>

namespace media::ffmpeg::graph {

V4l2CaptureBuffers::V4l2CaptureBuffers(std::unique_ptr<V4l2CaptureDevice> session)
    : m_session(std::move(session))
{
}

V4l2CaptureBuffers::~V4l2CaptureBuffers()
{
    for (const auto& slot : m_slots) {
        for (const Plane& plane : slot) ::munmap(plane.address, plane.length);
    }
    // Closing the owned session after unmapping releases the driver's buffer allocation.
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
    if (!request.count) return Prepared::failure(ErrorInfo::allocationFailed("V4L2 receiver allocated no buffers"));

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
