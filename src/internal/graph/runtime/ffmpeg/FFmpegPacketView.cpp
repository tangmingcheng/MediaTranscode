#include "internal/graph/runtime/buffer/MediaVideoDecodeBuffer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketView.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/sync/MediaScheduledAccessUnit.h"
#include "internal/graph/runtime/buffer/MediaEncodedAudioLineageBuffer.h"

namespace media::ffmpeg::graph {

AVPacket* FFmpegPacketView::writablePacket(const MediaBufferRef& buffer) noexcept
{
    if (auto* source = dynamic_cast<MediaVideoDecodeBuffer*>(buffer.get()))
        return writablePacket(source->media());
    if (auto* canonical = dynamic_cast<MediaCanonicalAccessUnitBuffer*>(buffer.get()))
        return writablePacket(canonical->media());
    if (auto* encoded = dynamic_cast<MediaEncodedAudioLineageBuffer*>(buffer.get()))
        return writablePacket(encoded->media());
    auto* packetBuffer = dynamic_cast<FFmpegPacketBuffer*>(buffer.get());
    return packetBuffer ? packetBuffer->packet() : nullptr;
}

const AVPacket* FFmpegPacketView::packet(const MediaBufferRef& buffer) noexcept
{
    if (const auto* source = dynamic_cast<const MediaVideoDecodeBuffer*>(buffer.get()))
        return packet(source->media());
    if (const auto* canonical = dynamic_cast<const MediaCanonicalAccessUnitBuffer*>(buffer.get()))
        return packet(canonical->media());
    if (const auto* encoded = dynamic_cast<const MediaEncodedAudioLineageBuffer*>(buffer.get()))
        return packet(encoded->media());
    const auto* packetBuffer = dynamic_cast<const FFmpegPacketBuffer*>(buffer.get());
    return packetBuffer ? packetBuffer->packet() : nullptr;
}

const AVPacket* FFmpegPacketView::muxPacket(const MediaBufferRef& buffer) noexcept
{
    const auto* scheduled = dynamic_cast<const MediaScheduledAccessUnit*>(buffer.get());
    return packet(scheduled ? scheduled->media() : buffer);
}

std::shared_ptr<const MediaCanonicalLineage>
FFmpegPacketView::canonicalLineage(const MediaBufferRef& buffer) noexcept
{
    const auto* canonical = dynamic_cast<const MediaCanonicalAccessUnitBuffer*>(buffer.get());
    return canonical ? canonical->lineage() : nullptr;
}

const std::shared_ptr<MediaGraphPayloadCreditLease>&
FFmpegPacketView::payloadCredit(const MediaBufferRef& buffer) noexcept
{
    if (const auto* source = dynamic_cast<const MediaVideoDecodeBuffer*>(buffer.get()))
        return payloadCredit(source->media());
    if (const auto* canonical =
            dynamic_cast<const MediaCanonicalAccessUnitBuffer*>(buffer.get())) {
        return payloadCredit(canonical->media());
    }
    if (const auto* encoded =
            dynamic_cast<const MediaEncodedAudioLineageBuffer*>(buffer.get())) {
        return payloadCredit(encoded->media());
    }
    return buffer->payloadCredit();
}

bool FFmpegPacketView::isPacket(const MediaBufferRef& buffer) noexcept
{
    return packet(buffer) != nullptr;
}

} // namespace media::ffmpeg::graph
