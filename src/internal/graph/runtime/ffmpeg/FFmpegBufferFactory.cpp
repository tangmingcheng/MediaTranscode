#include "internal/graph/runtime/ffmpeg/FFmpegBufferFactory.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketView.h"
#include "internal/graph/runtime/resource/MediaSharedAllocationGeometryProbe.h"

#include "internal/graph/runtime/ffmpeg/FFmpegDescriptorMapper.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
#include "internal/graph/runtime/ffmpeg/MediaFramePayloadFootprint.h"

#include <cstring>
#include <utility>

namespace media::ffmpeg::graph {

::media::Result<MediaSharedAllocationGeometry> FFmpegBufferFactory::packetAllocationGeometry()
{
    return probeMediaSharedAllocationGeometry<FFmpegPacketBuffer>(
        std::type_identity<std::pmr::polymorphic_allocator<FFmpegPacketBuffer>>{});
}
::media::Result<MediaSharedAllocationGeometry> FFmpegBufferFactory::frameAllocationGeometry(bool hardware)
{
    if (hardware) return probeMediaSharedAllocationGeometry<HardwareFrameBuffer>(
        std::type_identity<MediaLineageAllocator<HardwareFrameBuffer>>{});
    return probeMediaSharedAllocationGeometry<FFmpegFrameBuffer>(
        std::type_identity<MediaLineageAllocator<FFmpegFrameBuffer>>{});
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::makeEof(MediaStreamKind streamKind)
{
    auto buffer = makeMediaBufferRef<MediaControlBuffer>(MediaControlBufferKind::Eof);
    buffer->setStreamKind(streamKind);
    return ::media::Result<MediaBufferRef>::success(std::move(buffer));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::makeFlush(MediaStreamKind streamKind)
{
    auto buffer = makeMediaBufferRef<MediaControlBuffer>(MediaControlBufferKind::Flush);
    buffer->setStreamKind(streamKind);
    return ::media::Result<MediaBufferRef>::success(std::move(buffer));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::wrapInputFormatContext(::media::ffmpeg::InputFormatContextPtr context)
{
    if (!context) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("wrapInputFormatContext failed: context is null"));
    }

    auto created = FFmpegFormatContextBuffer::createInput(std::move(context));
    if (!created) {
        return ::media::Result<MediaBufferRef>::failure(created.error());
    }
    return ::media::Result<MediaBufferRef>::success(MediaBufferRef(std::move(created).value()));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::wrapOutputFormatContext(::media::ffmpeg::OutputFormatContextPtr context)
{
    if (!context) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("wrapOutputFormatContext failed: context is null"));
    }

    return ::media::Result<MediaBufferRef>::success(
        makeMediaBufferRef<FFmpegFormatContextBuffer>(std::move(context)));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::borrowFormatContext(AVFormatContext* context)
{
    if (!context) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("borrowFormatContext failed: context is null"));
    }

    return ::media::Result<MediaBufferRef>::success(
        makeMediaBufferRef<FFmpegFormatContextBuffer>(context));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::wrapCodecContext(::media::ffmpeg::CodecContextPtr context,
    std::optional<MediaVideoEncoderCompletionContract> preparedEncoder)
{
    if (!context) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("wrapCodecContext failed: context is null"));
    }

    return ::media::Result<MediaBufferRef>::success(
        makeMediaBufferRef<FFmpegCodecContextBuffer>(std::move(context), std::move(preparedEncoder)));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::borrowCodecContext(AVCodecContext* context)
{
    if (!context) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("borrowCodecContext failed: context is null"));
    }

    return ::media::Result<MediaBufferRef>::success(
        makeMediaBufferRef<FFmpegCodecContextBuffer>(context));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::cloneCodecParameters(const AVStream* stream)
{
    if (!stream) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("cloneCodecParameters failed: stream is null"));
    }

    if (!stream->codecpar) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("cloneCodecParameters failed: stream codec parameters are null"));
    }

    auto parameters = ::media::ffmpeg::makeCodecParameters();
    if (!parameters) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::allocationFailed("cloneCodecParameters failed: avcodec_parameters_alloc returned null"));
    }

    const int copyRet = avcodec_parameters_copy(parameters.get(), stream->codecpar);
    if (copyRet < 0) {
        return ::media::Result<MediaBufferRef>::failure(
            FFmpegGraphError::fromCode(copyRet, "avcodec_parameters_copy"));
    }

    auto buffer = makeMediaBufferRef<FFmpegCodecParametersBuffer>(std::move(parameters));
    MediaFormatDescriptor descriptor = FFmpegDescriptorMapper::fromStream(stream);
    buffer->setStreamKind(descriptor.streamKind);
    buffer->setPayloadKind(MediaPayloadKind::CodecParameters);
    buffer->setFormatDescriptor(descriptor);

    MediaTimeDescriptor timeDescriptor;
    timeDescriptor.timeBase = descriptor.time.timeBase;
    timeDescriptor.frameRate = descriptor.time.frameRate;
    timeDescriptor.startTime = descriptor.time.startTime;
    timeDescriptor.duration = descriptor.time.duration;
    buffer->setTimeDescriptor(timeDescriptor);

    return ::media::Result<MediaBufferRef>::success(std::move(buffer));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::cloneCodecParameters(const FFmpegInputStreamSnapshot& stream)
{
    auto parameters = stream.cloneCodecParameters();
    if (!parameters) return ::media::Result<MediaBufferRef>::failure(parameters.error());
    auto buffer = makeMediaBufferRef<FFmpegCodecParametersBuffer>(std::move(parameters).value());
    buffer->setStreamKind(stream.streamKind);
    buffer->setPayloadKind(MediaPayloadKind::CodecParameters);
    buffer->setFormatDescriptor(stream.format);
    buffer->setTimeDescriptor(stream.time);
    return ::media::Result<MediaBufferRef>::success(std::move(buffer));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::wrapPacket(std::pmr::memory_resource& allocation, ::media::ffmpeg::PacketPtr packet,
                                                                 MediaStreamKind streamKind,
                                                                 std::optional<MediaPacketSourceTiming> sourceTiming,
                                                                 std::optional<MediaDemuxPacketProvenance> provenance,
                                                                 std::optional<MediaRtpPacketProvenance> rtpProvenance,
                                                                 std::optional<std::chrono::steady_clock::time_point> encodedAt)
{
    if (!packet) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("wrapPacket failed: packet is null"));
    }

    if (rtpProvenance && (sourceTiming || provenance ||
            rtpProvenance->ingressSequence == 0 || rtpProvenance->firstReceivedAtNs <= 0)) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Raw RTP packet requires exclusive provenance, a nonzero sequence and a positive receive time"));
    }
    auto buffer = std::allocate_shared<FFmpegPacketBuffer>(
        std::pmr::polymorphic_allocator<FFmpegPacketBuffer>{&allocation}, std::move(packet), std::move(sourceTiming), std::move(provenance),
        std::move(rtpProvenance), encodedAt);
    buffer->setStreamKind(streamKind);
    buffer->setPayloadKind(MediaPayloadKind::Packet);
    if (const auto* packetBuffer = dynamic_cast<const FFmpegPacketBuffer*>(buffer.get())) {
        if (const AVPacket* avPacket = packetBuffer->packet()) {
            buffer->setTimestamps(avPacket->pts, avPacket->dts, avPacket->duration);
        }
    }

    return ::media::Result<MediaBufferRef>::success(std::move(buffer));
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::clonePacket(const MediaBufferRef& source,
                                                                 MediaStreamKind streamKind)
{
    const auto* buffer = FFmpegPacketView::packetBuffer(source);
    const AVPacket* packet = buffer ? buffer->packet() : nullptr;
    if (!packet) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("clonePacket failed: packet is null"));
    }

    auto cloned = ::media::ffmpeg::makePacket();
    if (!cloned) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::allocationFailed("clonePacket failed: av_packet_alloc returned null"));
    }

    if (packet->size > 0) {
        const int payloadRet = av_new_packet(cloned.get(), packet->size);
        if (payloadRet < 0) {
            return ::media::Result<MediaBufferRef>::failure(
                FFmpegGraphError::fromCode(payloadRet, "av_new_packet"));
        }
        if (packet->data) {
            std::memcpy(cloned->data, packet->data, static_cast<std::size_t>(packet->size));
        }
    }

    const int ret = av_packet_copy_props(cloned.get(), packet);
    if (ret < 0) {
        return ::media::Result<MediaBufferRef>::failure(
            FFmpegGraphError::fromCode(ret, "av_packet_copy_props"));
    }

    return wrapPacket(*std::pmr::new_delete_resource(), std::move(cloned), streamKind,
                      std::nullopt, std::nullopt, std::nullopt, buffer->encodedAt());
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::wrapFrame(::media::ffmpeg::FramePtr frame,
                                                               MediaStreamKind streamKind, MediaLineageAllocationScope allocation)
{
    if (!frame) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("wrapFrame failed: frame is null"));
    }

    if (const auto* prepared = std::get_if<MediaPreparedLineageAllocation>(&allocation); prepared && !prepared->resource)
        return ::media::Result<MediaBufferRef>::failure(::media::ErrorInfo::invalidArgument("Frame allocation resource missing"));
    try {
        auto footprint = MediaFramePayloadFootprint::logicalBytes(*frame, streamKind);
        if (!footprint) return ::media::Result<MediaBufferRef>::failure(footprint.error());
        const bool hardware = frame->hw_frames_ctx != nullptr;
        MediaBufferRef buffer;

        if (hardware) {
            MediaHardwareDescriptor hw;
            hw.frameKind = MediaHardwareFrameKind::Hardware;
            hw.zeroCopyPreferred = true;
            buffer = std::allocate_shared<HardwareFrameBuffer>(MediaLineageAllocator<HardwareFrameBuffer>(allocation), std::move(frame), std::move(hw), footprint.value());
        } else {
            buffer = std::allocate_shared<FFmpegFrameBuffer>(MediaLineageAllocator<FFmpegFrameBuffer>(allocation), std::move(frame), footprint.value());
        }

        const auto* frameBuffer = dynamic_cast<const FFmpegFrameBuffer*>(buffer.get());
        const AVFrame* avFrame = frameBuffer ? frameBuffer->frame() : nullptr;
        if (avFrame) {
            buffer->setStreamKind(streamKind);
            buffer->setPayloadKind(MediaPayloadKind::Frame);
            buffer->setTimestamps(avFrame->pts, avFrame->pkt_dts, avFrame->duration);
            buffer->setFormatDescriptor(FFmpegDescriptorMapper::fromFrame(avFrame, streamKind));
        }

        return ::media::Result<MediaBufferRef>::success(std::move(buffer));
    } catch (const std::bad_alloc&) {
        return ::media::Result<MediaBufferRef>::failure(::media::ErrorInfo::allocationFailed("Frame wrapper metadata budget exhausted"));
    }
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::cloneFrame(
    const MediaBufferRef& source, MediaStreamKind streamKind)
{
    const AVFrame* frame = FFmpegFrameView::frame(source);
    if (!frame) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("cloneFrame failed: frame is null"));
    }

    auto cloned = ::media::ffmpeg::makeFrame();
    if (!cloned) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::allocationFailed("cloneFrame failed: av_frame_alloc returned null"));
    }

    const int ret = av_frame_ref(cloned.get(), frame);
    if (ret < 0) {
        return ::media::Result<MediaBufferRef>::failure(
            FFmpegGraphError::fromCode(ret, "av_frame_ref"));
    }

    const auto* sourceReadiness = FFmpegFrameView::readiness(source);
    auto sourceResource = sourceReadiness ? sourceReadiness->resource() : nullptr;
    if (sourceReadiness && sourceReadiness->kind() == MediaVideoFrameReadiness::Kind::CudaEvent && !sourceResource)
        return ::media::Result<MediaBufferRef>::failure(::media::ErrorInfo::notInitialized("CUDA readiness allocation resource missing"));
    MediaLineageAllocationScope allocation = sourceResource
        ? MediaLineageAllocationScope(MediaPreparedLineageAllocation{std::move(sourceResource)})
        : MediaLineageAllocationScope(MediaRuntimeLineageAllocation{});
    auto wrapped = wrapFrame(std::move(cloned), streamKind, std::move(allocation));
    if (!wrapped) return wrapped;
    auto* target = dynamic_cast<FFmpegFrameBuffer*>(wrapped.value().get());
    if (!target) return ::media::Result<MediaBufferRef>::failure(
        ::media::ErrorInfo::internalError("Cloned frame lacks storage"));
    if (sourceReadiness) {
        auto bound = target->setReadiness(*sourceReadiness);
        if (!bound) return ::media::Result<MediaBufferRef>::failure(bound.error());
    }
    if (auto received = FFmpegFrameView::videoIngressNs(source)) {
        auto bound = target->bindVideoIngress(*received);
        if (!bound) return ::media::Result<MediaBufferRef>::failure(bound.error());
    }
    const auto& payloadCredit = FFmpegFrameView::payloadCredit(source);
    if (payloadCredit) {
        if (auto status = wrapped.value()->attachPayloadCredit(payloadCredit);
            !status) {
            return ::media::Result<MediaBufferRef>::failure(status.error());
        }
    }
    return wrapped;
}

::media::Result<MediaBufferRef> FFmpegBufferFactory::wrapHardwareFrame(::media::ffmpeg::FramePtr frame,
                                                                       MediaHardwareDescriptor hardware,
                                                                       MediaStreamKind streamKind)
{
    if (!frame || !frame->hw_frames_ctx)
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument("wrapHardwareFrame requires a hardware frame"));
    auto wrapped = wrapFrame(std::move(frame), streamKind, MediaRuntimeLineageAllocation{});
    if (!wrapped) return wrapped;
    wrapped.value()->setHardwareDescriptor(std::move(hardware));
    return wrapped;
}

} // namespace media::ffmpeg::graph
