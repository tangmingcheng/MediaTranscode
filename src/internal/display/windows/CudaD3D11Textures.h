#pragma once

#include "internal/display/windows/D3D11PresentationDevice.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"

#include <memory>

struct AVBufferRef;

namespace media::display {

// One reusable NV12 plane pair per presentation worker. The CUDA device
// reference must outlive the graphics registrations and the private stream.
class CudaD3D11Textures final {
public:
    static Result<bool> probeNv12Mapping(const D3D11PresentationDevice& target);
    static Result<std::unique_ptr<CudaD3D11Textures>> open(
        const D3D11PresentationDevice& target, AVBufferRef* cudaDevice, int width, int height);
    ~CudaD3D11Textures();
    CudaD3D11Textures(const CudaD3D11Textures&) = delete;
    CudaD3D11Textures& operator=(const CudaD3D11Textures&) = delete;

    Status transfer(const ffmpeg::graph::MediaBufferRef& buffer);
    ID3D11ShaderResourceView* luma() const noexcept;
    ID3D11ShaderResourceView* chroma() const noexcept;
    Status close();

private:
    struct State;
    CudaD3D11Textures();
    std::unique_ptr<State> m_state;
};

} // namespace media::display
