#include "internal/graph/runtime/capture/RkHdmiCaptureSession.h"

#ifdef __linux__
#include "internal/graph/runtime/capture/RkHdmiAudioDevice.h"
#include "internal/graph/runtime/capture/RkHdmiAudioProbe.h"

#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace media::ffmpeg::graph {

RkHdmiCaptureSession::~RkHdmiCaptureSession()
{
    if (m_descriptor >= 0) ::close(m_descriptor);
}

Result<std::unique_ptr<RkHdmiCaptureSession>> RkHdmiCaptureSession::open(const std::string& devicePath)
{
    using Prepared = Result<std::unique_ptr<RkHdmiCaptureSession>>;
    if (devicePath.empty() || devicePath.find('\0') != std::string::npos) {
        return Prepared::failure(ErrorInfo::invalidArgument("HDMI capture requires a valid device path"));
    }
    auto session = std::unique_ptr<RkHdmiCaptureSession>(new RkHdmiCaptureSession);
    session->m_descriptor = ::open(devicePath.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (session->m_descriptor < 0) {
        const int error = errno;
        return Prepared::failure(ErrorInfo::ioFailure("cannot open HDMI capture device " + devicePath, error));
    }
    // Subscribe first so a change during probing cannot silently invalidate the initial facts.
    v4l2_event_subscription subscription{};
    subscription.type = V4L2_EVENT_SOURCE_CHANGE;
    if (::ioctl(session->m_descriptor, VIDIOC_SUBSCRIBE_EVENT, &subscription) < 0) {
        const int error = errno;
        return Prepared::failure(ErrorInfo::ioFailure("HDMI VIDIOC_SUBSCRIBE_EVENT", error));
    }
    auto video = probeRkHdmiVideoSignal(session->m_descriptor, RkHdmiOpenProbe{});
    if (!video) return Prepared::failure(video.error());
    auto audio = probeRkHdmiAudioRate(session->m_descriptor);
    if (!audio) return Prepared::failure(audio.error());
    session->m_video = video.value();
    if (audio.value()) {
        auto pcm = resolveRkHdmiCapturePcm();
        if (!pcm) return Prepared::failure(pcm.error());
        auto opened = AlsaCapturePcm::open(pcm.value(), *audio.value());
        if (!opened) return Prepared::failure(opened.error());
        session->m_audio = RkHdmiAudioSource{*audio.value(), std::move(opened.value())};
    }
    auto status = session->checkSourceEvents();
    if (!status) return Prepared::failure(status.error());
    return Prepared::success(std::move(session));
}

Result<void> RkHdmiCaptureSession::verifySignal(const RkHdmiProbeTrigger& trigger) const
{
    auto current = probeRkHdmiVideoSignal(m_descriptor, trigger);
    if (!current) return Result<void>::failure(current.error());
    const auto& before = m_video.timings;
    const auto& after = current.value().timings;
    const auto& layout = current.value().layout;
    if (before.width != after.width || before.height != after.height ||
        before.interlaced != after.interlaced || before.pixelclock != after.pixelclock ||
        before.hfrontporch != after.hfrontporch || before.hsync != after.hsync ||
        before.hbackporch != after.hbackporch || before.vfrontporch != after.vfrontporch ||
        before.vsync != after.vsync || before.vbackporch != after.vbackporch ||
        m_video.layout.pixelformat != layout.pixelformat || m_video.layout.field != layout.field ||
        m_video.layout.num_planes != layout.num_planes)
        return Result<void>::failure(ErrorInfo::hardwareUnavailable(
            "HDMI input timing or pixel format changed; reopen capture"));
    for (unsigned i = 0; i < layout.num_planes; ++i) {
        const auto& expected = m_video.layout.plane_fmt[i];
        const auto& actual = layout.plane_fmt[i];
        if (expected.bytesperline != actual.bytesperline || expected.sizeimage != actual.sizeimage)
            return Result<void>::failure(ErrorInfo::hardwareUnavailable(
                "HDMI input plane layout changed; reopen capture"));
    }
    return Result<void>::success();
}

Result<void> RkHdmiCaptureSession::checkSourceEvents() const
{
    v4l2_event event{};
    for (;;) {
        pollfd readiness{m_descriptor, POLLPRI, 0};
        const int ready = ::poll(&readiness, 1, 0);
        if (ready < 0) {
            const int error = errno;
            if (error == EINTR) continue;
            return Result<void>::failure(ErrorInfo::ioFailure("poll HDMI source events", error));
        }
        if (readiness.revents & (POLLNVAL | POLLHUP)) {
            return Result<void>::failure(ErrorInfo::hardwareUnavailable("HDMI capture descriptor disconnected"));
        }
        // A capture queue may report POLLERR before STREAMON. Only POLLPRI
        // signals that a subscribed device event can be dequeued.
        if (!(readiness.revents & POLLPRI)) return Result<void>::success();
        if (::ioctl(m_descriptor, VIDIOC_DQEVENT, &event) < 0) {
            const int error = errno;
            if (error == EINTR) continue;
            if (error == EAGAIN) return Result<void>::success();
            return Result<void>::failure(ErrorInfo::ioFailure("HDMI VIDIOC_DQEVENT", error));
        }
        if (event.type == V4L2_EVENT_SOURCE_CHANGE) {
            const RkHdmiSourceChange change{event.sequence, event.u.src_change.changes};
            if (auto status = verifySignal(change); !status) return status;
            return Result<void>::failure(ErrorInfo::hardwareUnavailable(
                "HDMI source changed; reopen capture with the newly detected timing"));
        }
    }
}

} // namespace media::ffmpeg::graph
#endif
