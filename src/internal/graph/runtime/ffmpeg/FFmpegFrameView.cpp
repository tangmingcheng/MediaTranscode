#include "internal/graph/runtime/buffer/MediaVideoDecodeBuffer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/sync/MediaCanonicalVideoFrameBuffer.h"
#include "internal/graph/sync/lineage/MediaVideoDisplayLineage.h"

namespace media::ffmpeg::graph {

namespace {
FFmpegFrameBuffer* frameStorage(const MediaBufferRef& buffer) noexcept
{
    if (auto* source = dynamic_cast<MediaVideoDecodeBuffer*>(buffer.get()))
        return frameStorage(source->media());
    if (auto* canonical = dynamic_cast<MediaCanonicalVideoFrameBuffer*>(buffer.get()))
        return frameStorage(canonical->media());
    return dynamic_cast<FFmpegFrameBuffer*>(buffer.get());
}
} // namespace

AVFrame* FFmpegFrameView::writableFrame(const MediaBufferRef& buffer) noexcept
{
    auto* storage = frameStorage(buffer);
    return storage ? storage->frame() : nullptr;
}

const AVFrame* FFmpegFrameView::frame(const MediaBufferRef& buffer) noexcept
{
    const auto* storage = frameStorage(buffer);
    return storage ? storage->frame() : nullptr;
}

std::optional<std::int64_t> FFmpegFrameView::videoIngressNs(const MediaBufferRef& buffer) noexcept
{
    const auto* storage = frameStorage(buffer);
    return storage ? storage->videoIngressNs() : std::nullopt;
}

std::shared_ptr<const MediaCanonicalLineage>
FFmpegFrameView::canonicalLineage(const MediaBufferRef& buffer) noexcept
{
    const auto* canonical = dynamic_cast<const MediaCanonicalVideoFrameBuffer*>(buffer.get());
    return canonical ? canonical->lineage() : nullptr;
}

std::shared_ptr<const MediaVideoDisplayLineage>
FFmpegFrameView::displayLineage(const MediaBufferRef& buffer) noexcept
{
    const auto* source = dynamic_cast<const MediaVideoDecodeBuffer*>(buffer.get());
    return source ? source->displayLineage() : nullptr;
}

const std::shared_ptr<MediaGraphPayloadCreditLease>&
FFmpegFrameView::payloadCredit(const MediaBufferRef& buffer) noexcept
{
    if (const auto* source = dynamic_cast<const MediaVideoDecodeBuffer*>(buffer.get()))
        return payloadCredit(source->media());
    if (const auto* canonical =
            dynamic_cast<const MediaCanonicalVideoFrameBuffer*>(buffer.get())) {
        return payloadCredit(canonical->media());
    }
    return buffer->payloadCredit();
}

const MediaVideoFrameReadiness* FFmpegFrameView::readiness(const MediaBufferRef& buffer) noexcept
{
    const auto* frame = frameStorage(buffer);
    return frame ? frame->readiness() : nullptr;
}

std::optional<std::uint64_t> FFmpegFrameView::generation(const MediaBufferRef& buffer) noexcept
{
    if (const auto lineage = canonicalLineage(buffer)) return lineage->generation;
    if (const auto display = displayLineage(buffer); display && display->accessUnit)
        return display->accessUnit->generation;
    return std::nullopt;
}

bool FFmpegFrameView::isFrame(const MediaBufferRef& buffer) noexcept
{
    return frame(buffer) != nullptr;
}

} // namespace media::ffmpeg::graph
