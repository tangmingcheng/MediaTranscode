#include "internal/graph/runtime/capture/V4l2CaptureBuffers.h"

#ifdef __linux__
#include "internal/graph/time/MediaSteadyClock.h"
#include <cerrno>
#include <new>
#include <sys/ioctl.h>

namespace media::ffmpeg::graph {

const v4l2_pix_format_mplane& V4l2CapturedFrame::layout() const noexcept
{
    return m_owner->m_session->layout();
}

int V4l2CapturedFrame::dmaBufDescriptor(std::size_t plane) const
{
    return m_owner->m_slots[m_index].at(plane).dmaFd;
}

V4l2CapturedFrame::~V4l2CapturedFrame()
{
    if (m_owner) m_owner->returnSlot(m_index);
}

Result<std::unique_ptr<V4l2CapturedFrame>> V4l2CaptureBuffers::dequeue()
{
    using Frame = Result<std::unique_ptr<V4l2CapturedFrame>>;
    if (!m_streaming) return Frame::failure(ErrorInfo::notInitialized("V4L2 capture has not started"));
    const int returnError = m_returnError.load();
    if (returnError) return Frame::failure(ErrorInfo::ioFailure("returning V4L2 frame to driver", returnError));
    auto events = m_session->checkSourceEvents();
    if (!events) return Frame::failure(events.error());

    auto frame = std::unique_ptr<V4l2CapturedFrame>(new (std::nothrow) V4l2CapturedFrame);
    if (!frame) return Frame::failure(ErrorInfo::allocationFailed("cannot allocate capture frame lease"));
    std::array<v4l2_plane, VIDEO_MAX_PLANES> planes{};
    v4l2_buffer buffer{};
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    buffer.memory = V4L2_MEMORY_MMAP;
    buffer.m.planes = planes.data();
    buffer.length = planes.size();
    int status;
    do {
        status = ::ioctl(m_session->descriptor(), VIDIOC_DQBUF, &buffer);
    } while (status < 0 && errno == EINTR);
    if (status < 0) {
        const int error = errno;
        if (error == EAGAIN) return Frame::failure(ErrorInfo::wouldBlock("V4L2 frame is not ready"));
        return Frame::failure(ErrorInfo::ioFailure("V4L2 VIDIOC_DQBUF", error));
    }
    frame->m_receivedAtNs = mediaSteadyClockNowNs();
    if (buffer.index >= m_slots.size()) return Frame::failure(ErrorInfo::ioFailure("invalid V4L2 slot index"));
    frame->m_owner = shared_from_this();
    frame->m_index = buffer.index;
    const auto leased = m_leasedSlots.fetch_add(1, std::memory_order_relaxed) + 1;
    if (leased > m_peakLeasedSlots) m_peakLeasedSlots = leased;
    const auto& slot = m_slots[buffer.index];
    if ((buffer.flags & V4L2_BUF_FLAG_ERROR) || buffer.length != slot.size()) {
        return Frame::failure(ErrorInfo::ioFailure("V4L2 returned a damaged frame or invalid plane count"));
    }
    for (std::size_t i = 0; i < slot.size(); ++i) {
        const auto& p = planes[i];
        if (p.bytesused > slot[i].length || p.data_offset >= p.bytesused ||
            (slot[i].dmaFd >= 0 && p.data_offset != 0)) {
            return Frame::failure(ErrorInfo::ioFailure("invalid V4L2 captured plane byte range"));
        }
        frame->m_planes[i] = {static_cast<const std::byte*>(slot[i].address) + p.data_offset,
                              p.bytesused - p.data_offset};
    }
    frame->m_planeCount = slot.size();
    frame->m_flags = buffer.flags;
    frame->m_sequence = buffer.sequence;
    frame->m_timestamp = buffer.timestamp;
    return Frame::success(std::move(frame));
}

} // namespace media::ffmpeg::graph
#endif
