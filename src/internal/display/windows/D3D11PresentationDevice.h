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
    IDXGIAdapter* adapter() const noexcept { return m_adapter.Get(); }
    ID3D11Device* device() const noexcept { return m_device.Get(); }

private:
    D3D11PresentationDevice() = default;
    Microsoft::WRL::ComPtr<IDXGIAdapter> m_adapter;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
};

} // namespace media::display
