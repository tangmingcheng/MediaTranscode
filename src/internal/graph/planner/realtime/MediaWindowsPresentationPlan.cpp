#ifdef _WIN32
#include "MediaWindowsPresentationPlan.h"

#include <utility>

namespace media::ffmpeg::graph {

Result<std::unique_ptr<display::WindowsSwapChain>> MediaWindowsPresentationPlan::openDesktop(
    const display::WindowsDesktopMode& mode) const
{
    DXGI_SWAP_CHAIN_DESC1 chain{};
    chain.Width = mode.desktopWidth;
    chain.Height = mode.desktopHeight;
    chain.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    chain.SampleDesc.Count = 1; // Flip model disallows multisampled buffers.
    chain.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    chain.BufferCount = 2; // Minimum flip queue for one visible and one writable buffer.
    chain.Scaling = DXGI_SCALING_NONE;
    chain.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    chain.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    return display::WindowsSwapChain::open(device, mode, chain);
}

Result<MediaWindowsPresentationPlan> MediaWindowsPresentationPlan::prepare(
    const std::string& port, int width, int height, AVPixelFormat format,
    const MediaPreparedVideoDecoder& decoder)
{
    using Plan = Result<MediaWindowsPresentationPlan>;
    if (format != AV_PIX_FMT_NV12)
        return Plan::failure(ErrorInfo::unsupported("CUDA desktop presentation requires NV12"));
    auto lease = display::WindowsPortLease::acquire(port);
    if (!lease) return Plan::failure(lease.error());
    auto selected = lease.value()->snapshot();
    if (!selected) return Plan::failure(selected.error());
    auto cuda = decoder.retainHardwareDevice();
    if (!cuda) return Plan::failure(cuda.error());
    auto target = display::D3D11PresentationDevice::open(selected.value().adapter);
    if (!target) return Plan::failure(target.error());
    auto planes = display::CudaD3D11Textures::open(target.value(), cuda.value().get(), width, height);
    if (!planes) return Plan::failure(planes.error());
    return Plan::success({std::move(lease).value(), selected.value().adapter, std::move(target).value(), std::move(planes).value()});
}

} // namespace media::ffmpeg::graph
#endif
