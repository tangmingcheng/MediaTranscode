#include "internal/display/windows/D3D11Nv12Renderer.h"
#include "Nv12Presentation_vertex.h"
#include "Nv12Presentation_pixel.h"

#include <utility>

namespace media::display {

Result<std::unique_ptr<D3D11Nv12Renderer>> D3D11Nv12Renderer::open(
    const D3D11PresentationDevice& target, const Nv12Conversion& conversion)
{
    using Renderer = Result<std::unique_ptr<D3D11Nv12Renderer>>;
    auto owner = std::unique_ptr<D3D11Nv12Renderer>(new D3D11Nv12Renderer);
    auto* device = target.device();
    device->GetImmediateContext(owner->m_context.GetAddressOf());
    auto hr = device->CreateVertexShader(mt_nv12_vertex, sizeof(mt_nv12_vertex), nullptr,
                                         owner->m_vertex.GetAddressOf());
    if (FAILED(hr)) return Renderer::failure(target.unavailable("NV12 vertex shader", hr));
    hr = device->CreatePixelShader(mt_nv12_pixel, sizeof(mt_nv12_pixel), nullptr,
                                   owner->m_pixel.GetAddressOf());
    if (FAILED(hr)) return Renderer::failure(target.unavailable("NV12 pixel shader", hr));
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxAnisotropy = 1;
    hr = device->CreateSamplerState(&sampler, owner->m_sampler.GetAddressOf());
    if (FAILED(hr)) return Renderer::failure(target.unavailable("NV12 plane sampler", hr));
    static_assert(sizeof(Nv12Conversion) == 4 * 16);
    D3D11_BUFFER_DESC constants{};
    constants.ByteWidth = sizeof(conversion);
    constants.Usage = D3D11_USAGE_IMMUTABLE;
    constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA data{&conversion, 0, 0};
    hr = device->CreateBuffer(&constants, &data, owner->m_conversion.GetAddressOf());
    if (FAILED(hr)) return Renderer::failure(target.unavailable("NV12 conversion matrix", hr));
    return Renderer::success(std::move(owner));
}

void D3D11Nv12Renderer::draw(ID3D11RenderTargetView* target, const D3D11_VIEWPORT& viewport,
                             ID3D11ShaderResourceView* y, ID3D11ShaderResourceView* uv)
{
    constexpr float black[] = {0, 0, 0, 1};
    m_context->ClearRenderTargetView(target, black);
    m_context->OMSetRenderTargets(1, &target, nullptr);
    m_context->RSSetViewports(1, &viewport);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_vertex.Get(), nullptr, 0);
    m_context->PSSetShader(m_pixel.Get(), nullptr, 0);
    m_context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
    m_context->PSSetConstantBuffers(0, 1, m_conversion.GetAddressOf());
    ID3D11ShaderResourceView* planes[] = {y, uv};
    m_context->PSSetShaderResources(0, 2, planes);
    m_context->Draw(3, 0);
    // Release pipeline references before CUDA remaps the planes or DXGI retires the window.
    ID3D11ShaderResourceView* empty[2]{};
    m_context->PSSetShaderResources(0, 2, empty);
    m_context->OMSetRenderTargets(0, nullptr, nullptr);
}

} // namespace media::display
