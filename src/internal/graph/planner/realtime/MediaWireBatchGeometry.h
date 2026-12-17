#pragma once

#include "internal/graph/planner/realtime/MediaWireTrafficEnvelope.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"

namespace media::ffmpeg::graph {

// The backlog always covers the burst. If a burst is smaller than one
// datagram the ledger still reserves one slot for the short datagram.
inline ::media::Result<std::uint64_t> wireBatchDatagrams(const MediaWireTrafficEnvelope& wire)
{
    if (!wire.burstWireBytes || !wire.maximumWireDatagramBytes)
        return ::media::Result<std::uint64_t>::failure(
            ::media::ErrorInfo::invalidArgument("wire batch requires burst and datagram geometry"));
    return MediaCheckedArithmetic::ceilScale(wire.burstWireBytes, 1,
        wire.maximumWireDatagramBytes, "wire burst batch datagrams");
}

} // namespace media::ffmpeg::graph