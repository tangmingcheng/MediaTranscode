#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "internal/graph/runtime/buffer/FFmpegCodecContextBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegCodecParametersBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegFormatContextBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegFrameBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegPacketBuffer.h"
#include "internal/graph/runtime/buffer/HardwareFrameBuffer.h"
#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "media_transcode/Result.h"
#include "internal/graph/runtime/resource/MediaSharedAllocationGeometry.h"
#include <memory_resource>

extern "C" {
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
}

namespace media::ffmpeg::graph {

class FFmpegBufferFactory final {
public:
    static ::media::Result<MediaSharedAllocationGeometry> packetAllocationGeometry();
    static ::media::Result<MediaSharedAllocationGeometry> frameAllocationGeometry(bool hardware);
    static ::media::Result<MediaBufferRef> makeEof(MediaStreamKind streamKind = MediaStreamKind::Control);
    static ::media::Result<MediaBufferRef> makeFlush(MediaStreamKind streamKind = MediaStreamKind::Control);

    static ::media::Result<MediaBufferRef> wrapInputFormatContext(::media::ffmpeg::InputFormatContextPtr context);
    static ::media::Result<MediaBufferRef> wrapOutputFormatContext(::media::ffmpeg::OutputFormatContextPtr context);
    static ::media::Result<MediaBufferRef> borrowFormatContext(AVFormatContext* context);

    static ::media::Result<MediaBufferRef> wrapCodecContext(::media::ffmpeg::CodecContextPtr context,
        std::optional<MediaVideoEncoderCompletionContract> preparedEncoder);
    static ::media::Result<MediaBufferRef> borrowCodecContext(AVCodecContext* context);
    static ::media::Result<MediaBufferRef> cloneCodecParameters(const AVStream* stream);
    static ::media::Result<MediaBufferRef> cloneCodecParameters(const FFmpegInputStreamSnapshot& stream);

    static ::media::Result<MediaBufferRef> wrapPacket(std::pmr::memory_resource& allocation, ::media::ffmpeg::PacketPtr packet,
                                                       MediaStreamKind streamKind,
                                                       std::optional<MediaPacketSourceTiming> sourceTiming,
                                                       std::optional<MediaDemuxPacketProvenance> provenance = std::nullopt,
                                                       std::optional<MediaRtpPacketProvenance> rtpProvenance = std::nullopt,
                                                       std::optional<std::chrono::steady_clock::time_point> encodedAt = std::nullopt);
    static ::media::Result<MediaBufferRef> clonePacket(const MediaBufferRef& source,
                                                       MediaStreamKind streamKind = MediaStreamKind::Unknown);

    static ::media::Result<MediaBufferRef> wrapFrame(::media::ffmpeg::FramePtr frame,
                                                      MediaStreamKind streamKind,
                                                      MediaLineageAllocationScope allocation);
    static ::media::Result<MediaBufferRef> cloneFrame(const MediaBufferRef& source,
                                                      MediaStreamKind streamKind = MediaStreamKind::Unknown);

    static ::media::Result<MediaBufferRef> wrapHardwareFrame(::media::ffmpeg::FramePtr frame,
                                                              MediaHardwareDescriptor hardware,
                                                              MediaStreamKind streamKind = MediaStreamKind::Video);
};

} // namespace media::ffmpeg::graph
