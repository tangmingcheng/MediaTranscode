#include "internal/graph/runtime/ffmpeg/platform/MediaCudaDriverLibrary.h"
#include "internal/display/windows/D3D11PresentationDevice.h"

#include <dxgi1_4.h>
#include <ffnvcodec/dynlink_cuda.h>
#include <utility>

namespace media::display {
ErrorInfo D3D11PresentationDevice::unavailable(const char* operation, int code)
{
    return ErrorInfo::make(ErrorCode::HardwareUnavailable, operation, code);
}
using Adapter = Microsoft::WRL::ComPtr<IDXGIAdapter>;

Result<Adapter> D3D11PresentationDevice::currentAdapter(WindowsAdapterId id)
{
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    auto hr = CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(hr)) return Result<Adapter>::failure(unavailable("CreateDXGIFactory1", hr));
    Adapter adapter;
    hr = factory->EnumAdapterByLuid(LUID{id.low, id.high}, IID_PPV_ARGS(adapter.GetAddressOf()));
    if (FAILED(hr)) return Result<Adapter>::failure(unavailable("EnumAdapterByLuid", hr));
    return Result<Adapter>::success(std::move(adapter));
}

Result<D3D11PresentationDevice> D3D11PresentationDevice::open(WindowsAdapterId adapter)
{
    using Device = Result<D3D11PresentationDevice>;
    auto current = currentAdapter(adapter);
    if (!current) return Device::failure(current.error());
    D3D11PresentationDevice target(adapter);
    target.m_adapter = std::move(current).value();

    // The connector chooses the adapter. A default or software device cannot
    // establish that this specific display can consume the decoder surface.
    const auto hr = D3D11CreateDevice(target.m_adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                           nullptr, 0, D3D11_SDK_VERSION, target.m_device.GetAddressOf(), nullptr, nullptr);
    if (FAILED(hr)) return Device::failure(unavailable("D3D11CreateDevice", hr));
    return Device::success(std::move(target));
}

Result<int> D3D11PresentationDevice::cudaDevice() const
{
    ffmpeg::graph::MediaCudaDriverLibrary driver;
    const auto initialize = driver.symbol<tcuInit>("cuInit");
    const auto lookup = driver.symbol<tcuD3D11GetDevice>("cuD3D11GetDevice");
    if (!initialize || !lookup)
        return Result<int>::failure(ErrorInfo::unsupported("CUDA D3D11 driver entry points unavailable"));
    auto status = initialize(0);
    if (status != CUDA_SUCCESS) return Result<int>::failure(unavailable("cuInit", status));
    CUdevice device{};
    status = lookup(&device, m_adapter.Get());
    if (status != CUDA_SUCCESS) return Result<int>::failure(unavailable("cuD3D11GetDevice", status));
    return Result<int>::success(device);
}

Result<bool> D3D11PresentationDevice::supportsTextureSampling(DXGI_FORMAT format) const
{
    UINT support{};
    const auto hr = m_device->CheckFormatSupport(format, &support);
    if (FAILED(hr)) return Result<bool>::failure(unavailable("CheckFormatSupport", hr));
    constexpr UINT required = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE;
    return Result<bool>::success((support & required) == required);
}

} // namespace media::display
