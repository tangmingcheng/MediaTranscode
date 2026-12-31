#pragma once

#ifdef _WIN32
#include "MediaPresentationSurface.h"
#include "internal/display/windows/D3D11Nv12Renderer.h"
#include "internal/display/windows/WindowsPortLease.h"
#include "internal/display/windows/WindowsSwapChain.h"
#include "internal/display/windows/CudaD3D11Textures.h"
#include "internal/graph/runtime/buffer/MediaPreparedVideoDecoder.h"

namespace media::ffmpeg::graph {

struct MediaWindowsPresentationPlan final {
    std::unique_ptr<display::WindowsPortLease> lease;
    MediaPresentationSurface surface;
    display::D3D11PresentationDevice device;
    std::unique_ptr<display::CudaD3D11Textures> textures;

    std::unique_ptr<display::D3D11Nv12Renderer> renderer;

    Result<std::unique_ptr<display::WindowsSwapChain>> openDesktop(
        const display::WindowsDesktopMode& mode) const;
    static D3D11_VIEWPORT fitViewport(const display::WindowsDesktopMode& mode, double aspect);
    static Result<MediaWindowsPresentationPlan> prepare(const std::string& port,
        int width, int height, MediaPresentationSurface surface, const MediaPreparedVideoDecoder& decoder);
};

} // namespace media::ffmpeg::graph
#endif
