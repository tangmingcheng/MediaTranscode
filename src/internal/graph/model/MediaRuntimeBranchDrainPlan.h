#pragma once

#include "internal/graph/model/MediaPayloadKind.h"
#include "internal/graph/time/MediaRunningTime.h"

namespace media::ffmpeg::graph {

// Ordered EOS drains accepted media; all workers must exit before retirement.
// Silence measures real payload progress, ordered EOS publication and worker
// exits, never process calls or wakeups. This is a failure-detection policy,
// not a CPU/driver execution-time guarantee or network residence budget.
// Resource ownership persists until physical asynchronous retirement completes.
struct MediaRuntimeBranchDrainPlan final {
    MediaRunningTime maximumProgressSilence;
};

enum class MediaDrainPayload { Other, Media, Datagrams };

constexpr MediaDrainPayload drainPayload(MediaPayloadKind kind) noexcept
{
    switch (kind) {
    case MediaPayloadKind::Frame:
    case MediaPayloadKind::Packet:
    case MediaPayloadKind::TsAccessUnit:
        return MediaDrainPayload::Media;
    case MediaPayloadKind::ScheduledDatagramBatch:
    case MediaPayloadKind::WireDatagramBatch:
    case MediaPayloadKind::ScheduledWireDatagramBatch:
    case MediaPayloadKind::MpegTsProtocolDatagramBatch:
        return MediaDrainPayload::Datagrams;
    default:
        return MediaDrainPayload::Other;
    }
}
} // namespace media::ffmpeg::graph
