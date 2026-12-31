#include "internal/graph/runtime/buffer/MediaVideoDecodeBuffer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketView.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/sync/MediaScheduledAccessUnit.h"
#include "internal/graph/runtime/buffer/MediaEncodedAudioLineageBuffer.h"
#include "internal/graph/sync/lineage/MediaCodecLineage.h"

#include <limits>
#include <utility>

namespace media::ffmpeg::graph {

FFmpegPacketBuffer* FFmpegPacketView::packetBuffer(const MediaBufferRef& buffer) noexcept
{
    if (auto* source = dynamic_cast<MediaVideoDecodeBuffer*>(buffer.get()))
        return packetBuffer(source->media());
    if (auto* canonical = dynamic_cast<MediaCanonicalAccessUnitBuffer*>(buffer.get()))
        return packetBuffer(canonical->media());
    if (auto* encoded = dynamic_cast<MediaEncodedAudioLineageBuffer*>(buffer.get()))
        return packetBuffer(encoded->media());
    return dynamic_cast<FFmpegPacketBuffer*>(buffer.get());
}

AVPacket* FFmpegPacketView::writablePacket(const MediaBufferRef& buffer) noexcept
{
    auto* source = packetBuffer(buffer);
    return source ? source->packet() : nullptr;
}

const AVPacket* FFmpegPacketView::packet(const MediaBufferRef& buffer) noexcept
{
    return writablePacket(buffer);
}

const AVPacket* FFmpegPacketView::muxPacket(const MediaBufferRef& buffer) noexcept
{
    const auto* scheduled = dynamic_cast<const MediaScheduledAccessUnit*>(buffer.get());
    return packet(scheduled ? scheduled->media() : buffer);
}

namespace {
::media::Result<MediaVideoIngressLineage> rawVideoPacketLineage(const MediaRtpPacketProvenance& raw)
{
    using Result = ::media::Result<MediaVideoIngressLineage>;
    // RTCP starts at generation zero. Codec tokens reserve zero for an
    // invalid identity. Translate only this local, unsynchronized observation.
    if (raw.ingressGeneration == (std::numeric_limits<std::uint64_t>::max)())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "RTP ingress generation exceeds the codec token range"));
    return Result::success({raw.ingressGeneration + 1, raw.firstReceivedAtNs, std::nullopt});
}
} // namespace

::media::Result<MediaVideoIngressLineage>
FFmpegPacketView::videoPacketLineage(
    const MediaBufferRef& buffer, MediaVideoDecodeLineageProduct product)
{
    using Result = ::media::Result<MediaVideoIngressLineage>;
    const auto* packet = packetBuffer(buffer);
    if (!packet || packet->streamKind() != MediaStreamKind::Video ||
        packet->sourceTiming().has_value() == packet->rtpProvenance().has_value()) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video ingress requires exactly one packet timing origin"));
    }
    const auto& timing = packet->sourceTiming();
    switch (product) {
    case MediaVideoDecodeLineageProduct::Canonical:
        if (auto canonical = canonicalLineage(buffer);
            timing && canonical && canonical->generation == timing->generation)
            return Result::success({std::move(canonical), timing->ingressNs, std::nullopt});
        break;
    case MediaVideoDecodeLineageProduct::SourceAccessUnit:
        if (auto* source = dynamic_cast<const MediaVideoDecodeBuffer*>(buffer.get());
            timing && source && !source->decodedSequence() &&
            source->lineage()->generation == timing->generation)
            return Result::success({source->lineage(), timing->ingressNs, std::nullopt});
        break;
    case MediaVideoDecodeLineageProduct::Ingress:
        if (packet != buffer.get()) break;
        if (timing) return Result::success({timing->generation, timing->ingressNs, std::nullopt});
        return rawVideoPacketLineage(*packet->rtpProvenance());
    }
    return Result::failure(::media::ErrorInfo::invalidArgument(
        "Decoder packet does not match its planned lineage or generation"));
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
