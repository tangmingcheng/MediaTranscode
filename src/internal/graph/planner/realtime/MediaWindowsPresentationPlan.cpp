#ifdef _WIN32
#include "MediaWindowsPresentationPlan.h"

#include <utility>
#include <algorithm>
extern "C" {
#include <libavutil/csp.h>
#include <libavutil/pixdesc.h>
}

namespace media::ffmpeg::graph {
namespace {
Result<display::Nv12Conversion> planConversion(MediaPresentationSurface surface, int width, int height)
{
    using Conversion = Result<display::Nv12Conversion>;
    if (width <= 0 || height <= 0 || surface.format != AV_PIX_FMT_NV12)
        return Conversion::failure(ErrorInfo::unsupported("CUDA desktop presentation requires NV12"));
    if (surface.primaries != AVCOL_PRI_BT709 || surface.transfer != AVCOL_TRC_BT709 ||
        surface.matrix != AVCOL_SPC_BT709)
        return Conversion::failure(ErrorInfo::unsupported("Desktop SDR shader requires explicit BT.709 colorimetry"));
    if (surface.range != AVCOL_RANGE_MPEG && surface.range != AVCOL_RANGE_JPEG)
        return Conversion::failure(ErrorInfo::unsupported("Missing NV12 sample range"));
    int x{}, y{};
    const auto* coefficients = av_csp_luma_coeffs_from_avcsp(surface.matrix);
    if (!coefficients || av_chroma_location_enum_to_pos(&x, &y, surface.chroma) < 0)
        return Conversion::failure(ErrorInfo::unsupported("Missing NV12 coefficients or chroma location"));
    const double kr = av_q2d(coefficients->cr);
    const double kb = av_q2d(coefficients->cb);
    const double kg = av_q2d(coefficients->cg);
    // UNORM samples, BT.709 studio codes Y 16..235 and C 16..240, neutral C 128.
    const bool limited = surface.range == AVCOL_RANGE_MPEG;
    const double ySpan = limited ? 219 : 255;
    const double cSpan = limited ? 224 : 255;
    const double black = limited ? 16 : 0;
    const auto row = [&](float (&values)[4], double u, double v) {
        values[0] = static_cast<float>(255 / ySpan);
        values[1] = static_cast<float>(255 * u / cSpan);
        values[2] = static_cast<float>(255 * v / cSpan);
        values[3] = static_cast<float>(-black / ySpan - 128 * (u + v) / cSpan);
    };
    display::Nv12Conversion matrix{};
    row(matrix.red, 0, 2 * (1 - kr));
    row(matrix.green, -2 * kb * (1 - kb) / kg, -2 * kr * (1 - kr) / kg);
    row(matrix.blue, 2 * (1 - kb), 0);
    // FFmpeg reports siting in 1/256 luma pixels relative to the top-left sample.
    matrix.chromaOffset[0] = static_cast<float>((0.5 - x / 256.0) / width);
    matrix.chromaOffset[1] = static_cast<float>((0.5 - y / 256.0) / height);
    return Conversion::success(matrix);
}
} // namespace

D3D11_VIEWPORT MediaWindowsPresentationPlan::fitViewport(const display::WindowsDesktopMode& mode, double aspect)
{
    const double width = mode.desktopWidth;
    const double height = mode.desktopHeight;
    const double fittedWidth = std::min(width, height * aspect);
    const double fittedHeight = std::min(height, width / aspect);
    return {static_cast<float>((width - fittedWidth) / 2), static_cast<float>((height - fittedHeight) / 2),
            static_cast<float>(fittedWidth), static_cast<float>(fittedHeight), 0, 1};
}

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
    const std::string& port, int width, int height, MediaPresentationSurface surface,
    const MediaPreparedVideoDecoder& decoder)
{
    using Plan = Result<MediaWindowsPresentationPlan>;
    auto conversion = planConversion(surface, width, height);
    if (!conversion) return Plan::failure(conversion.error());
    auto lease = display::WindowsPortLease::acquire(port);
    if (!lease) return Plan::failure(lease.error());
    auto selected = lease.value()->snapshot();
    if (!selected) return Plan::failure(selected.error());
    if (!selected.value())
        return Plan::failure(ErrorInfo::hardwareUnavailable("Unknown HDMI port: " + port));
    auto cuda = decoder.retainHardwareDevice();
    if (!cuda) return Plan::failure(cuda.error());
    auto target = display::D3D11PresentationDevice::open(selected.value()->adapter);
    if (!target) return Plan::failure(target.error());
    auto planes = display::CudaD3D11Textures::open(target.value(), cuda.value().get(), width, height);
    if (!planes) return Plan::failure(planes.error());
    auto renderer = display::D3D11Nv12Renderer::open(target.value(), conversion.value());
    if (!renderer) return Plan::failure(renderer.error());
    return Plan::success({std::move(lease).value(), surface, std::move(target).value(),
                          std::move(planes).value(), std::move(renderer).value()});
}

} // namespace media::ffmpeg::graph
#endif
