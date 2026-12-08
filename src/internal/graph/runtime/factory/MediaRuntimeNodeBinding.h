#pragma once

#include "internal/graph/core/MediaNodeId.h"
#include "internal/graph/model/MediaNodeKind.h"
#include "internal/graph/planner/realtime/MediaPreparedRealtimeInput.h"

namespace media::ffmpeg::graph {

inline bool acceptsPreparedInput(MediaNodeKind node, MediaPreparedRealtimeInputKind input) noexcept
{
    switch (input) {
    case MediaPreparedRealtimeInputKind::Generic:
    case MediaPreparedRealtimeInputKind::MpegTs:
        return node == MediaNodeKind::RealtimeInput;
    case MediaPreparedRealtimeInputKind::RawRtp:
        return node == MediaNodeKind::RawRtpInput;
    case MediaPreparedRealtimeInputKind::Capture:
        return node == MediaNodeKind::CaptureInput;
    }
    return false;
}

struct MediaPreparedRealtimeInputBinding final {
    MediaNodeId nodeId;
    MediaPreparedRealtimeInputKind expectedKind;
    MediaPreparedRealtimeInput prepared;
};

} // namespace media::ffmpeg::graph
