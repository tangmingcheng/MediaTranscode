#pragma once

#include "internal/display/windows/D3D11PresentationDevice.h"

#include <memory>

namespace media::display {

struct Nv12Conversion {
    float red[4];
    float green[4];
    float blue[4];
    float chromaOffset[4];
};

class D3D11Nv12Renderer final {
public:
    static Result<std::unique_ptr<D3D11Nv12Renderer>> open(
        const D3D11PresentationDevice& target, const Nv12Conversion& conversion);
    void draw(ID3D11RenderTargetView* target, const D3D11_VIEWPORT& viewport,
              ID3D11ShaderResourceView* y, ID3D11ShaderResourceView* uv);

private:
    D3D11Nv12Renderer() = default;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixel;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sampler;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_conversion;
};

} // namespace media::display
