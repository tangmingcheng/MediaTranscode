#pragma once

#include "internal/graph/model/MediaDemuxPacketProvenance.h"
#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "media_transcode/Result.h"

#include <cstdint>
#include <deque>
#include <optional>
#include "internal/graph/protocol/codec/MediaHevcRandomAccess.h"

namespace media::ffmpeg::graph {

struct MediaDemuxPreparedPacket final {
    ::media::ffmpeg::PacketPtr packet;
    MediaDemuxPacketProvenance provenance;
};

struct MediaDemuxInputSession final {
    ::media::ffmpeg::InputFormatContextPtr context;
    std::deque<MediaDemuxPreparedPacket> replay;
    std::uint64_t nextLiveOrdinal = 0;
    std::optional<MediaHevcRandomAccess> hevcAccess{};

    ::media::Result<bool> admitLivePacket(const AVPacket& packet)
    {
        if (!hevcAccess || !packet.data || packet.size <= 0)
            return ::media::Result<bool>::success(true);
        return hevcAccess->admit(packet.stream_index, (packet.flags & AV_PKT_FLAG_KEY) != 0,
            {packet.data, static_cast<std::size_t>(packet.size)});
    }
};

class MediaDemuxInputBuffer {
public:
    virtual ~MediaDemuxInputBuffer() = default;
    virtual ::media::Result<MediaDemuxInputSession> takeDemuxSession() = 0;
};

} // namespace media::ffmpeg::graph
