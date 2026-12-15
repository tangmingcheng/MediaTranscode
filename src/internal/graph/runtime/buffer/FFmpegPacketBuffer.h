#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "internal/graph/runtime/buffer/MediaBuffer.h"
#include "internal/graph/model/MediaPacketSourceTiming.h"
#include "internal/graph/model/MediaDemuxPacketProvenance.h"
#include "internal/graph/model/MediaRtpPacketProvenance.h"

#include <chrono>

extern "C" {
#include <libavcodec/packet.h>
}

namespace media::ffmpeg::graph {

class FFmpegPacketBuffer final : public MediaBuffer {
public:
    FFmpegPacketBuffer(::media::ffmpeg::PacketPtr packet,
                       std::optional<MediaPacketSourceTiming> sourceTiming,
                       std::optional<MediaDemuxPacketProvenance> provenance =
                           std::nullopt,
                       std::optional<MediaRtpPacketProvenance> rtpProvenance = std::nullopt,
                       std::optional<std::chrono::steady_clock::time_point> encodedAt = std::nullopt);

    MediaBufferType type() const noexcept override;
    // Counts packet payload plus every FFmpeg side-data payload. Object allocator
    // overhead is owned by the runtime pool budget rather than this payload budget.
    std::optional<std::uint64_t> payloadFootprintBytes() const noexcept override;

    AVPacket* packet() noexcept;
    const AVPacket* packet() const noexcept;
    ::media::ffmpeg::PacketPtr takePacket() noexcept;
    const std::optional<MediaPacketSourceTiming>& sourceTiming() const noexcept;
    const std::optional<MediaDemuxPacketProvenance>& demuxProvenance() const noexcept;
    const std::optional<MediaRtpPacketProvenance>& rtpProvenance() const noexcept;

    std::optional<std::chrono::steady_clock::time_point> encodedAt() const noexcept { return m_encodedAt; }

private:
    std::optional<std::chrono::steady_clock::time_point> m_encodedAt;
    ::media::ffmpeg::PacketPtr m_packet;
    std::optional<MediaPacketSourceTiming> m_sourceTiming;
    std::optional<MediaDemuxPacketProvenance> m_demuxProvenance;
    std::optional<MediaRtpPacketProvenance> m_rtpProvenance;
};

} // namespace media::ffmpeg::graph
