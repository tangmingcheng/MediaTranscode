#include "internal/display/windows/CudaD3D11Textures.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoFrameReadiness.h"
#include "internal/graph/runtime/ffmpeg/platform/MediaCudaCanvasResources.h"

extern "C" {
#include <libavutil/hwcontext_cuda.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
}

#include <array>
#include <utility>

namespace media::display {
namespace {
namespace cuda = ffmpeg::graph::cuda_canvas;
using ffmpeg::graph::FFmpegFrameView;
using ffmpeg::graph::MediaCudaDriverLibrary;
using Textures = Result<std::unique_ptr<CudaD3D11Textures>>;

CUcontext deviceContext(const AVBufferRef* ref)
{
    if (!ref || !ref->data || ref->size < sizeof(AVHWDeviceContext)) return nullptr;
    const auto* device = reinterpret_cast<const AVHWDeviceContext*>(ref->data);
    if (device->type != AV_HWDEVICE_TYPE_CUDA || !device->hwctx) return nullptr;
    return static_cast<const AVCUDADeviceContext*>(device->hwctx)->cuda_ctx;
}

struct Interop final {
    MediaCudaDriverLibrary library;
    tcuCtxPushCurrent_v2* push = library.symbol<tcuCtxPushCurrent_v2>("cuCtxPushCurrent_v2");
    tcuCtxPopCurrent_v2* pop = library.symbol<tcuCtxPopCurrent_v2>("cuCtxPopCurrent_v2");
    tcuCtxGetDevice* device = library.symbol<tcuCtxGetDevice>("cuCtxGetDevice");
    tcuGraphicsD3D11RegisterResource* attach = library.symbol<tcuGraphicsD3D11RegisterResource>("cuGraphicsD3D11RegisterResource");
    tcuGraphicsUnregisterResource* detach = library.symbol<tcuGraphicsUnregisterResource>("cuGraphicsUnregisterResource");
    tcuGraphicsMapResources* map = library.symbol<tcuGraphicsMapResources>("cuGraphicsMapResources");
    tcuGraphicsUnmapResources* unmap = library.symbol<tcuGraphicsUnmapResources>("cuGraphicsUnmapResources");
    tcuGraphicsSubResourceGetMappedArray* array = library.symbol<tcuGraphicsSubResourceGetMappedArray>("cuGraphicsSubResourceGetMappedArray");
    tcuMemcpy2DAsync_v2* copy = library.symbol<tcuMemcpy2DAsync_v2>("cuMemcpy2DAsync_v2");
    tcuStreamSynchronize* sync = library.symbol<tcuStreamSynchronize>("cuStreamSynchronize");

    bool available() const noexcept
    {
        return push && pop && device && attach && detach && map && unmap && array && copy && sync;
    }
};

struct Plane {
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    UINT rows{};
    int bytes{};
};
} // namespace

struct CudaD3D11Textures::State {
    Interop api;
    ffmpeg::BufferRefPtr device;
    CUcontext context{};
    int width{};
    int height{};
    cuda::OwnedStream stream;
    std::array<Plane, 2> planes{};
    std::array<CUgraphicsResource, 2> handles{};
    bool mapped{};

    Status createPlanes(const D3D11PresentationDevice& target)
    {
        constexpr std::array formats{DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8G8_UNORM};
        for (unsigned i = 0; i < planes.size(); ++i) {
            auto support = target.supportsTextureSampling(formats[i]);
            if (!support) return Status::failure(support.error());
            if (!support.value()) return Status::failure(ErrorInfo::unsupported("NV12 plane sampling unavailable"));
            auto& plane = planes[i];
            plane.bytes = av_image_get_linesize(AV_PIX_FMT_NV12, width, i);
            if (plane.bytes <= 0) return Status::failure(ErrorInfo::invalidArgument("Invalid NV12 plane width"));
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = i == 0 ? width : width / 2;
            desc.Height = i == 0 ? height : height / 2;
            plane.rows = desc.Height;
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = formats[i];
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            auto hr = target.device()->CreateTexture2D(&desc, nullptr, plane.texture.GetAddressOf());
            if (FAILED(hr)) return Status::failure(ErrorInfo::make(ErrorCode::HardwareUnavailable, "CreateTexture2D", hr));
            hr = target.device()->CreateShaderResourceView(plane.texture.Get(), nullptr, plane.view.GetAddressOf());
            if (FAILED(hr)) return Status::failure(ErrorInfo::make(ErrorCode::HardwareUnavailable, "CreateShaderResourceView", hr));
            const auto code = api.attach(&handles[i], plane.texture.Get(), CU_GRAPHICS_REGISTER_FLAGS_NONE);
            if (code != CUDA_SUCCESS) return cuda::status(code, "cuGraphicsD3D11RegisterResource");
        }
        return Status::success();
    }

    CUresult unmap() noexcept
    {
        if (!mapped) return CUDA_SUCCESS;
        auto code = api.unmap(static_cast<unsigned>(handles.size()), handles.data(), stream.get());
        if (code == CUDA_SUCCESS) mapped = false;
        return code;
    }

    // Mapping can change the CUarray on every call. Never cache it across frames.
    Status mapPlanes(const AVFrame* source)
    {
        auto code = api.map(static_cast<unsigned>(handles.size()), handles.data(), stream.get());
        if (code != CUDA_SUCCESS) return cuda::status(code, "cuGraphicsMapResources");
        mapped = true;
        cuda::CompletionScope completion(api.sync, stream.get());
        const char* operation = "cuGraphicsSubResourceGetMappedArray";
        for (unsigned i = 0; i < planes.size(); ++i) {
            CUarray array{};
            operation = "cuGraphicsSubResourceGetMappedArray";
            code = api.array(&array, handles[i], 0, 0);
            if (code != CUDA_SUCCESS) break;
            if (!source) continue;
            CUDA_MEMCPY2D region{};
            region.srcMemoryType = CU_MEMORYTYPE_DEVICE;
            region.srcDevice = reinterpret_cast<CUdeviceptr>(source->data[i]);
            region.srcPitch = source->linesize[i];
            region.dstMemoryType = CU_MEMORYTYPE_ARRAY;
            region.dstArray = array;
            region.WidthInBytes = planes[i].bytes;
            region.Height = planes[i].rows;
            operation = "cuMemcpy2DAsync_v2";
            code = api.copy(&region, stream.get());
            if (code != CUDA_SUCCESS) break;
        }
        const auto released = unmap();
        const auto done = completion.complete();
        if (code != CUDA_SUCCESS) return cuda::status(code, operation);
        if (released != CUDA_SUCCESS) return cuda::status(released, "cuGraphicsUnmapResources");
        return cuda::status(done, "CUDA display stream completion");
    }

    CUresult release() noexcept
    {
        if (!handles[0] && !handles[1]) return CUDA_SUCCESS;
        cuda::ContextScope current(api.push, api.pop);
        auto code = current.open(context);
        if (code != CUDA_SUCCESS) return code;
        code = unmap();
        if (code != CUDA_SUCCESS) return code;
        for (auto& handle : handles) {
            if (!handle) continue;
            const auto detached = api.detach(handle);
            if (detached == CUDA_SUCCESS) handle = nullptr;
            else if (code == CUDA_SUCCESS) code = detached;
        }
        const auto popped = current.close();
        return code == CUDA_SUCCESS ? popped : code;
    }

    ~State() { cuda::reportCleanup(release(), "display_unregister"); }
};

CudaD3D11Textures::CudaD3D11Textures() : m_state(std::make_unique<State>()) {}
CudaD3D11Textures::~CudaD3D11Textures() = default;

Result<bool> CudaD3D11Textures::probeNv12Mapping(const D3D11PresentationDevice& target)
{
    using Probe = Result<bool>;
    auto ordinal = target.cudaDevice();
    if (!ordinal) return Probe::failure(ordinal.error());
    const auto name = std::to_string(ordinal.value());
    AVBufferRef* raw = nullptr;
    const int code = av_hwdevice_ctx_create(&raw, AV_HWDEVICE_TYPE_CUDA, name.c_str(), nullptr, 0);
    if (code < 0) return Probe::failure(ffmpeg::graph::FFmpegGraphError::fromCode(code, "CUDA display probe"));
    ffmpeg::BufferRefPtr device(raw);

    // Test the format's smallest complete chroma block, independent of monitor
    // presence. Session admission still has to map the actual source dimensions.
    const auto* format = av_pix_fmt_desc_get(AV_PIX_FMT_NV12);
    if (!format) return Probe::failure(ErrorInfo::unsupported("NV12 descriptor unavailable"));
    auto pair = open(target, device.get(), 1 << format->log2_chroma_w, 1 << format->log2_chroma_h);
    if (!pair) return Probe::failure(pair.error());
    auto closed = pair.value()->close();
    if (!closed) return Probe::failure(closed.error());
    return Probe::success(true);
}

Textures CudaD3D11Textures::open(const D3D11PresentationDevice& target, AVBufferRef* cudaDevice, int width, int height)
{
    if (width <= 0 || height <= 0 || width % 2 || height % 2 || !deviceContext(cudaDevice))
        return Textures::failure(ErrorInfo::invalidArgument("Expected even NV12 geometry and CUDA device"));
    auto adapter = target.cudaDevice();
    if (!adapter) return Textures::failure(adapter.error());
    auto textures = std::unique_ptr<CudaD3D11Textures>(new CudaD3D11Textures);
    auto& state = *textures->m_state;
    if (!state.api.available()) return Textures::failure(ErrorInfo::hardwareUnavailable("CUDA D3D11 interop exports missing"));
    state.device = ffmpeg::makeBufferRef(cudaDevice);
    if (!state.device) return Textures::failure(ErrorInfo::allocationFailed("CUDA display device reference"));
    state.context = deviceContext(state.device.get());
    state.width = width;
    state.height = height;
    cuda::ContextScope current(state.api.push, state.api.pop);
    auto code = current.open(state.context);
    if (code != CUDA_SUCCESS) return Textures::failure(cuda::status(code, "CUDA display context push").error());
    CUdevice ordinal{};
    code = state.api.device(&ordinal);
    if (code != CUDA_SUCCESS) return Textures::failure(cuda::status(code, "cuCtxGetDevice").error());
    if (ordinal != adapter.value()) return Textures::failure(ErrorInfo::unsupported("CUDA frame and HDMI adapter differ"));
    auto status = state.stream.initialize(state.api.library, state.context);
    if (status) status = state.createPlanes(target);
    if (status) status = state.mapPlanes(nullptr);
    if (!status) return Textures::failure(status.error());
    if (auto restored = cuda::status(current.close(), "CUDA display context restore"); !restored)
        return Textures::failure(restored.error());
    return Textures::success(std::move(textures));
}

Status CudaD3D11Textures::transfer(const ffmpeg::graph::MediaBufferRef& buffer)
{
    const auto* frame = buffer ? FFmpegFrameView::frame(buffer) : nullptr;
    if (!frame || !FFmpegFrameView::payloadCredit(buffer) || !frame->hw_frames_ctx ||
        !frame->hw_frames_ctx->data || frame->hw_frames_ctx->size < sizeof(AVHWFramesContext))
        return Status::failure(ErrorInfo::invalidArgument("CUDA display requires a credited hardware frame"));
    auto& state = *m_state;
    const auto& pool = *reinterpret_cast<const AVHWFramesContext*>(frame->hw_frames_ctx->data);
    if (!state.handles[0] || !state.handles[1] || state.mapped || frame->format != AV_PIX_FMT_CUDA ||
        pool.format != AV_PIX_FMT_CUDA || pool.sw_format != AV_PIX_FMT_NV12 ||
        deviceContext(pool.device_ref) != state.context || frame->width != state.width || frame->height != state.height)
        return Status::failure(ErrorInfo::invalidArgument("CUDA display surface contract mismatch"));
    for (unsigned i = 0; i < state.planes.size(); ++i)
        if (!frame->data[i] || frame->linesize[i] < state.planes[i].bytes)
            return Status::failure(ErrorInfo::invalidArgument("CUDA display plane or pitch invalid"));
    const auto* readiness = FFmpegFrameView::readiness(buffer);
    if (!readiness) return Status::failure(ErrorInfo::notInitialized("Missing CUDA frame readiness"));
    if (auto ready = readiness->ensureCompleted(); !ready) return ready;
    cuda::ContextScope current(state.api.push, state.api.pop);
    if (auto pushed = cuda::status(current.open(state.context), "CUDA display context push"); !pushed) return pushed;
    auto result = state.mapPlanes(frame);
    if (!result) return result;
    return cuda::status(current.close(), "CUDA display context restore");
}

ID3D11ShaderResourceView* CudaD3D11Textures::luma() const noexcept { return m_state->planes[0].view.Get(); }
ID3D11ShaderResourceView* CudaD3D11Textures::chroma() const noexcept { return m_state->planes[1].view.Get(); }

Status CudaD3D11Textures::close()
{
    return cuda::status(m_state->release(), "CUDA display texture release");
}

} // namespace media::display
