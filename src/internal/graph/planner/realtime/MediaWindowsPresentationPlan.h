#pragma once

#ifdef _WIN32
#include "internal/display/windows/WindowsPortLease.h"
#include "internal/display/windows/CudaD3D11Textures.h"
#include "internal/graph/runtime/buffer/MediaPreparedVideoDecoder.h"

namespace media::ffmpeg::graph {

struct MediaWindowsPresentationPlan final {
    std::unique_ptr<display::WindowsPortLease> lease;
    display::WindowsAdapterId adapter;
    display::D3D11PresentationDevice device;
    std::unique_ptr<display::CudaD3D11Textures> textures;

    static Result<MediaWindowsPresentationPlan> prepare(const std::string& port,
        int width, int height, AVPixelFormat format, const MediaPreparedVideoDecoder& decoder);
};

} // namespace media::ffmpeg::graph
#endif
