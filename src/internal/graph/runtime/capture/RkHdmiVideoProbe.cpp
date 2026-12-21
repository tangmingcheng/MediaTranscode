#include "internal/graph/runtime/capture/RkHdmiVideoProbe.h"

#ifdef __linux__
#include <cerrno>
#include <cstring>
#include <sys/ioctl.h>

namespace media::ffmpeg::graph {
namespace {

Result<void> queryReceiver(int descriptor, unsigned long request, void* value, const char* operation)
{
    int status;
    do {
        status = ::ioctl(descriptor, request, value);
    } while (status < 0 && errno == EINTR);
    if (status < 0) {
        const int error = errno;
        return Result<void>::failure(ErrorInfo::ioFailure(operation, error));
    }
    return Result<void>::success();
}

} // namespace

Result<RkHdmiVideoSignal> probeRkHdmiVideoSignal(int videoDescriptor)
{
    using Probe = Result<RkHdmiVideoSignal>;
    v4l2_capability capability{};
    auto status = queryReceiver(videoDescriptor, VIDIOC_QUERYCAP, &capability, "HDMI VIDIOC_QUERYCAP");
    if (!status) return Probe::failure(status.error());
    if (std::strncmp(reinterpret_cast<const char*>(capability.driver), "rk_hdmirx",
                     sizeof(capability.driver)) != 0) {
        return Probe::failure(ErrorInfo::unsupported("capture descriptor does not identify an RK HDMI receiver"));
    }
    const auto caps = capability.capabilities & V4L2_CAP_DEVICE_CAPS
        ? capability.device_caps : capability.capabilities;
    constexpr auto required = V4L2_CAP_VIDEO_CAPTURE_MPLANE | V4L2_CAP_STREAMING;
    if ((caps & required) != required) {
        return Probe::failure(ErrorInfo::unsupported("HDMI receiver lacks streaming multi-planar capture"));
    }

    v4l2_control power{};
    power.id = V4L2_CID_DV_RX_POWER_PRESENT;
    status = queryReceiver(videoDescriptor, VIDIOC_G_CTRL, &power, "HDMI VIDIOC_G_CTRL power present");
    if (!status) return Probe::failure(status.error());
    if (!power.value) return Probe::failure(ErrorInfo::hardwareUnavailable("HDMI input has no source power"));

    v4l2_dv_timings timings{};
    status = queryReceiver(videoDescriptor, VIDIOC_QUERY_DV_TIMINGS, &timings, "HDMI VIDIOC_QUERY_DV_TIMINGS");
    if (!status) {
        const auto& error = status.error();
        if (error.nativeCode == ENOLINK) {
            return Probe::failure(ErrorInfo::make(ErrorCode::HardwareUnavailable,
                "HDMI VIDIOC_QUERY_DV_TIMINGS: no input signal", error.nativeCode));
        }
        if (error.nativeCode == ENOLCK) {
            return Probe::failure(ErrorInfo::make(ErrorCode::HardwareUnavailable,
                "HDMI VIDIOC_QUERY_DV_TIMINGS: receiver cannot lock to the input signal", error.nativeCode));
        }
        return Probe::failure(error);
    }
    if (timings.type != V4L2_DV_BT_656_1120 || !timings.bt.pixelclock ||
        !timings.bt.width || !timings.bt.height) {
        return Probe::failure(ErrorInfo::unsupported("HDMI receiver reported incomplete or unsupported wire timing"));
    }

    v4l2_format format{};
    format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    status = queryReceiver(videoDescriptor, VIDIOC_G_FMT, &format, "HDMI VIDIOC_G_FMT");
    if (!status) return Probe::failure(status.error());
    const auto& layout = format.fmt.pix_mp;
    if (layout.width != timings.bt.width || layout.height != timings.bt.height ||
        !layout.num_planes || layout.num_planes > VIDEO_MAX_PLANES) {
        return Probe::failure(ErrorInfo::ioFailure("HDMI capture layout does not match the locked signal"));
    }
    for (unsigned int i = 0; i < layout.num_planes; ++i) {
        if (!layout.plane_fmt[i].sizeimage) {
            return Probe::failure(ErrorInfo::ioFailure("HDMI capture plane has no buffer size"));
        }
    }
    return Probe::success({timings.bt, layout});
}

} // namespace media::ffmpeg::graph
#endif
