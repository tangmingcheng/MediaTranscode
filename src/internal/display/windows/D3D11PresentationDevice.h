#pragma once

#include "internal/display/windows/WindowsConnectorSnapshot.h"
#include "media_transcode/Result.h"

#include <d3d11.h>
#include <wrl/client.h>

namespace media::display {

class D3D11PresentationDevice final {
public:
    static Result<D3D11PresentationDevice> open(WindowsAdapterId adapter);
    Result<int> cudaDevice() const;
    Result<bool> supportsTextureSampling(DXGI_FORMAT format) const;
    static Result<Microsoft::WRL::ComPtr<IDXGIAdapter>> currentAdapter(WindowsAdapterId id);
    static ErrorInfo unavailable(const char* operation, int code);
    WindowsAdapterId identity() const noexcept { return m_identity; }
    ID3D11Device* device() const noexcept { return m_device.Get(); }

private:
    explicit D3D11PresentationDevice(WindowsAdapterId id) : m_identity(id) {}
    WindowsAdapterId m_identity;
    Microsoft::WRL::ComPtr<IDXGIAdapter> m_adapter;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
};

} // namespace media::display
