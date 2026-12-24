#ifdef _WIN32
#include "MediaWindowsPresentationPlan.h"

#include <utility>

namespace media::ffmpeg::graph {

Result<MediaWindowsPresentationPlan> MediaWindowsPresentationPlan::prepare(
    const std::string& port, int width, int height, AVPixelFormat format,
    const MediaPreparedVideoDecoder& decoder)
{
    using Plan = Result<MediaWindowsPresentationPlan>;
    if (port.empty()) return Plan::failure(ErrorInfo::invalidArgument("Missing HDMI port identity"));
    if (format != AV_PIX_FMT_NV12)
        return Plan::failure(ErrorInfo::unsupported("CUDA desktop presentation requires NV12"));
    const auto inventory = display::inspectHdmiConnectors();
    const display::WindowsConnectorSnapshot* selected = nullptr;
    for (const auto& connector : inventory.connectors) {
        if (connector.port != port) continue;
        if (selected) return Plan::failure(ErrorInfo::hardwareUnavailable("Ambiguous HDMI port identity"));
        selected = &connector;
    }
    if (!selected) return Plan::failure(ErrorInfo::hardwareUnavailable(
        inventory.errors.empty() ? "Unknown HDMI port: " + port : inventory.errors.front()));
    auto cuda = decoder.retainHardwareDevice();
    if (!cuda) return Plan::failure(cuda.error());
    auto target = display::D3D11PresentationDevice::open(selected->adapter);
    if (!target) return Plan::failure(target.error());
    auto planes = display::CudaD3D11Textures::open(target.value(), cuda.value().get(), width, height);
    if (!planes) return Plan::failure(planes.error());
    return Plan::success({port, selected->adapter, std::move(target).value(), std::move(planes).value()});
}

} // namespace media::ffmpeg::graph
#endif
