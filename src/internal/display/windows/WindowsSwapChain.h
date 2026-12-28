#pragma once

#include "internal/display/windows/D3D11PresentationDevice.h"
#include "internal/graph/model/MediaPresentationReceipt.h"
#include "internal/display/windows/WindowsPresentationWindow.h"

#include <dxgi1_2.h>

namespace media::display {

enum class WindowsPresentResult { Submitted, Busy, TopologyChanged, Occluded };

class WindowsSwapChain final {
public:
    static Result<std::unique_ptr<WindowsSwapChain>> open(const D3D11PresentationDevice& device,
        const WindowsDesktopMode& mode, const DXGI_SWAP_CHAIN_DESC1& description);
    bool invalidated() const noexcept { return m_window->invalidated(); }
    ID3D11RenderTargetView* target() const noexcept { return m_target.Get(); }
    Result<WindowsPresentResult> present(ffmpeg::graph::MediaPresentationReceipt& receipt);

private:
    WindowsSwapChain() = default;
    // Release back buffer references and swap chain before joining the window thread.
    std::unique_ptr<WindowsPresentationWindow> m_window;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> m_chain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_target;
    bool m_revealed{};
};

} // namespace media::display
