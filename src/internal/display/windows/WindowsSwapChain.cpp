#include "internal/display/windows/WindowsSwapChain.h"

#include <utility>

namespace media::display {
namespace {
using Microsoft::WRL::ComPtr;
using Output = Result<ComPtr<IDXGIOutput>>;
using Chain = Result<std::unique_ptr<WindowsSwapChain>>;

Output findOutput(IDXGIAdapter* adapter, const WindowsDesktopMode& mode)
{
    for (UINT index = 0; ; ++index) {
        ComPtr<IDXGIOutput> output;
        auto hr = adapter->EnumOutputs(index, output.GetAddressOf());
        if (hr == DXGI_ERROR_NOT_FOUND) break;
        if (FAILED(hr)) return Output::failure(D3D11PresentationDevice::unavailable("EnumOutputs", hr));
        DXGI_OUTPUT_DESC info{};
        hr = output->GetDesc(&info);
        if (FAILED(hr)) return Output::failure(D3D11PresentationDevice::unavailable("IDXGIOutput::GetDesc", hr));
        if (info.AttachedToDesktop && mode.sourceName == info.DeviceName)
            return Output::success(std::move(output));
    }
    return Output::failure(ErrorInfo::hardwareUnavailable("HDMI desktop source missing on selected adapter"));
}
} // namespace

Chain WindowsSwapChain::open(const D3D11PresentationDevice& device, const WindowsDesktopMode& mode,
                             const DXGI_SWAP_CHAIN_DESC1& description)
{
    if (description.Width != mode.desktopWidth || description.Height != mode.desktopHeight)
        return Chain::failure(ErrorInfo::invalidArgument("HDMI swap chain and desktop geometry differ"));
    // An adapter enumerated before hotplug can retain a stale factory snapshot.
    auto current = D3D11PresentationDevice::currentAdapter(device.identity());
    if (!current) return Chain::failure(current.error());
    auto output = findOutput(current.value().Get(), mode);
    if (!output) return Chain::failure(output.error());
    ComPtr<IDXGIFactory2> factory;
    auto hr = current.value()->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(hr)) return Chain::failure(D3D11PresentationDevice::unavailable("DXGI adapter factory", hr));
    auto window = WindowsPresentationWindow::open(mode);
    if (!window) return Chain::failure(window.error());
    auto owner = std::unique_ptr<WindowsSwapChain>(new WindowsSwapChain);
    owner->m_window = std::move(window).value();
    const auto handle = owner->m_window->handle();
    hr = factory->CreateSwapChainForHwnd(device.device(), handle, &description, nullptr,
        output.value().Get(), owner->m_chain.GetAddressOf());
    if (FAILED(hr)) return Chain::failure(D3D11PresentationDevice::unavailable("CreateSwapChainForHwnd", hr));
    hr = factory->MakeWindowAssociation(handle, DXGI_MWA_NO_WINDOW_CHANGES);
    if (FAILED(hr)) return Chain::failure(D3D11PresentationDevice::unavailable("MakeWindowAssociation", hr));
    ComPtr<ID3D11Texture2D> buffer;
    hr = owner->m_chain->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf()));
    if (FAILED(hr)) return Chain::failure(D3D11PresentationDevice::unavailable("DXGI back buffer", hr));
    hr = device.device()->CreateRenderTargetView(buffer.Get(), nullptr, owner->m_target.GetAddressOf());
    if (FAILED(hr)) return Chain::failure(D3D11PresentationDevice::unavailable("HDMI render target", hr));
    return Chain::success(std::move(owner));
}

Result<WindowsPresentResult> WindowsSwapChain::present(ffmpeg::graph::MediaPresentationReceipt& receipt)
{
    using State = WindowsPresentResult;
    using Delivery = Result<State>;
    if (invalidated()) return Delivery::success(State::TopologyChanged);
    const auto hr = m_chain->Present(0, DXGI_PRESENT_DO_NOT_WAIT | DXGI_PRESENT_RESTRICT_TO_OUTPUT);
    if (hr == S_OK) receipt.accept();
    if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return Delivery::success(State::Busy);
    if (hr == DXGI_STATUS_OCCLUDED) return Delivery::success(State::Occluded);
    if (hr == DXGI_STATUS_MODE_CHANGED || hr == DXGI_STATUS_MODE_CHANGE_IN_PROGRESS || invalidated())
        return Delivery::success(State::TopologyChanged);
    if (hr != S_OK) return Delivery::failure(D3D11PresentationDevice::unavailable("HDMI Present", hr));
    if (!m_revealed) {
        auto shown = m_window->reveal();
        if (!shown) return Delivery::failure(shown.error());
        m_revealed = true;
    }
    return Delivery::success(State::Submitted);
}

} // namespace media::display
