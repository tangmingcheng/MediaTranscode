#include "internal/graph/runtime/ffmpeg/platform/MediaRgaBuffer.h"

namespace media::ffmpeg::graph {
namespace {
using namespace rga;
class CpuMapping final {
public:
    explicit CpuMapping(const AVDRMObjectDescriptor& object)
        : object_(object), address_(mmap(nullptr, object.size, PROT_READ | PROT_WRITE,
            MAP_SHARED, object.fd, 0)) {}
    ~CpuMapping() { if (address_ != MAP_FAILED) munmap(address_, object_.size); }
    CpuMapping(const CpuMapping&) = delete;
    CpuMapping& operator=(const CpuMapping&) = delete;
    void* address() const { return address_; }
    int close() { const int rc = munmap(address_, object_.size); address_ = MAP_FAILED; return rc; }
private:
    const AVDRMObjectDescriptor& object_;
    void* address_;
};
class RgaCanvasAdapter final : public MediaVideoCanvasAdapter {
public:
    explicit RgaCanvasAdapter(AVBufferRef* frames) : frames_(makeBufferRef(frames)) {}
    ::media::Status validate(const AVFrame& source, const AVFrame& target,
        const MediaVideoCanvasRectangle& rectangle) override
    {
        ImportedBuffer src, dst;
        auto status = prepare(source, target, rectangle, src, dst);
        return dst.finish(src.finish(std::move(status)));
    }
    ::media::Status executeBatch(const MediaVideoCanvasCopyBatch& batch) override
    {
        // The clear overlaps every tile and must complete before the tile job.
        ImportedBuffer dst;
        std::array<ImportedBuffer, MaximumFixedCanvasTiles> sources;
        if (batch.tiles.size() > sources.size()) return invalid("RGA tile count exceeds the planned fixed grid");
        im_job_handle_t job = 0;
        struct CancelJob {
            im_job_handle_t& job;
            ~CancelJob() { if (job) imcancelJob(job); }
        } cancel{job};
        bool background = batch.copyBackground;
        std::size_t count = 0;
        auto status = batch.visit([&](const AVFrame& source, const MediaVideoCanvasRectangle& rect,
            const MediaVideoFrameReadiness& readiness) {
            if (readiness.kind() != MediaVideoFrameReadiness::Kind::Completed)
                return invalid("RGA canvas requires a completed producer operation");
            const im_rect from{0, 0, rect.width, rect.height};
            const im_rect to{rect.x, rect.y, rect.width, rect.height};
            if (background) {
                background = false;
                ImportedBuffer black;
                auto result = prepare(source, batch.target, rect, black, dst);
                if (result) result = rgaStatus(improcess(black.image, dst.image, {}, from, to, {}, IM_SYNC),
                    "RGA canvas synchronous background copy");
                return black.finish(std::move(result));
            }
            if (!job && !(job = imbeginJob()))
                return ::media::Status::failure(::media::ErrorInfo::hardwareUnavailable("RGA canvas begin tile job"));
            auto& src = sources[count++];
            auto result = prepare(source, batch.target, rect, src, dst);
            if (!result) return result;
            return rgaStatus(improcessTask(job, src.image, dst.image, {}, from, to, {}, nullptr, 0),
                "RGA canvas append tile");
        });
        if (job && status) {
            // Deployed librga removes the valid job from its map before the submit ioctl.
            status = MediaCanvasComposeObservation::measure(MediaCanvasComposeObservation::Stage::BatchCompletion,
                [&] { return rgaStatus(imendJob(std::exchange(job, 0), IM_SYNC), "RGA canvas synchronous tile job"); });
        } else if (job) {
            auto cleanup = rgaStatus(imcancelJob(std::exchange(job, 0)), "RGA canvas cancel tile job");
            if (!cleanup) {
                auto error = status.error();
                error.message += "; " + cleanup.error().describe();
                status = ::media::Status::failure(std::move(error));
            }
        }
        for (std::size_t i = 0; i < count; ++i) status = sources[i].finish(std::move(status));
        return dst.finish(std::move(status));
    }
    ::media::Status upload(const AVFrame& source, AVFrame& target) override
    { return transfer(source, target, false); }
    ::media::Status download(const AVFrame& source, AVFrame& target) override
    { return transfer(source, target, true); }
private:
    ::media::Status transfer(const AVFrame& source, AVFrame& target, bool download)
    {
        const auto& host = download ? target : source;
        const auto& hardware = download ? source : target;
        const auto* pool = reinterpret_cast<const AVHWFramesContext*>(frames_->data);
        if (host.hw_frames_ctx || host.format != pool->sw_format || source.width != target.width ||
            source.height != target.height) return invalid("RGA canvas staging differs from production pool");
        ImportedBuffer checked;
        auto status = describe(hardware, checked);
        if (!status) return status;
        status = checked.finish(std::move(status));
        if (!status) return status;
        const auto* drm = reinterpret_cast<const AVDRMFrameDescriptor*>(hardware.data[0]);
        const auto& object = drm->objects[0];
        CpuMapping mapping(object);
        if (mapping.address() == MAP_FAILED) return ::media::Status::failure(::media::ErrorInfo::ioFailure("canvas DRM mmap", errno));
        dma_buf_sync begin{};
        begin.flags = DMA_BUF_SYNC_START | (download ? DMA_BUF_SYNC_READ : DMA_BUF_SYNC_WRITE);
        if (ioctl(object.fd, DMA_BUF_IOCTL_SYNC, &begin) < 0) {
            const int error = errno;
            return ::media::Status::failure(::media::ErrorInfo::ioFailure("canvas DRM begin CPU access", error));
        }
        std::uint8_t* planes[4]{};
        int pitches[4]{};
        const auto& layer = drm->layers[0];
        for (int index = 0; index < layer.nb_planes; ++index) {
            planes[index] = static_cast<std::uint8_t*>(mapping.address()) + layer.planes[index].offset;
            pitches[index] = static_cast<int>(layer.planes[index].pitch);
        }
        const std::uint8_t* inputs[4]{};
        for (int index = 0; index < 4; ++index) inputs[index] = download ? planes[index] : host.data[index];
        if (download) av_image_copy(target.data, target.linesize, inputs, pitches,
            pool->sw_format, source.width, source.height);
        else av_image_copy(planes, pitches, inputs, source.linesize,
            pool->sw_format, source.width, source.height);
        dma_buf_sync end{};
        end.flags = DMA_BUF_SYNC_END | (download ? DMA_BUF_SYNC_READ : DMA_BUF_SYNC_WRITE);
        const int syncResult = ioctl(object.fd, DMA_BUF_IOCTL_SYNC, &end);
        const int syncError = errno;
        const int unmapResult = mapping.close();
        if (syncResult < 0) return ::media::Status::failure(::media::ErrorInfo::ioFailure("canvas DRM end CPU access", syncError));
        if (unmapResult < 0) return ::media::Status::failure(::media::ErrorInfo::ioFailure("canvas DRM munmap", errno));
        return ::media::Status::success();
    }
    ::media::Status prepare(const AVFrame& source, const AVFrame& target,
        const MediaVideoCanvasRectangle& rectangle, ImportedBuffer& src, ImportedBuffer& dst)
    {
        const auto* pool = reinterpret_cast<const AVHWFramesContext*>(frames_->data);
        if (!source.hw_frames_ctx || !target.hw_frames_ctx ||
            reinterpret_cast<const AVHWFramesContext*>(source.hw_frames_ctx->data)->sw_format != pool->sw_format ||
            reinterpret_cast<const AVHWFramesContext*>(target.hw_frames_ctx->data)->sw_format != pool->sw_format ||
            rectangle.width != source.width || rectangle.height != source.height || rectangle.x < 0 || rectangle.y < 0 ||
            rectangle.width > target.width || rectangle.height > target.height ||
            rectangle.x > target.width - rectangle.width || rectangle.y > target.height - rectangle.height)
            return invalid("RGA canvas tile format or rectangle differs from plan");
        auto status = describe(source, src);
        if (!status) return status;
        if (!dst.handle) {
            status = describe(target, dst);
            if (!status) return status;
        }
        const im_rect srcRect{0, 0, rectangle.width, rectangle.height};
        const im_rect dstRect{rectangle.x, rectangle.y, rectangle.width, rectangle.height};
        return rgaStatus(imcheck_t(src.image, dst.image, {}, srcRect, dstRect, {}, IM_SYNC), "RGA canvas capability check");
    }
    BufferRefPtr frames_;
};
}
::media::Result<std::unique_ptr<MediaVideoCanvasAdapter>> createMediaRgaCanvasAdapter(AVBufferRef* frames)
{
    return ::media::Result<std::unique_ptr<MediaVideoCanvasAdapter>>::success(std::make_unique<RgaCanvasAdapter>(frames));
}
} // namespace media::ffmpeg::graph
