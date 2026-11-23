#pragma once

#include "internal/graph/builder/segments/MediaRealtimeAvSyncInputEndpoints.h"
#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncRuntimePlan.h"
#include "media_transcode/Result.h"

#include "internal/graph/builder/segments/MediaVideoTranscodeBranchBuilder.h"

#include <string>

namespace media::ffmpeg::graph {

struct MediaRealtimeAvSyncInputSources final {
    MediaEndpoint videoPacket;
    MediaEndpoint audioPacket;
    MediaEndpoint protocolClock;
};

struct MediaRealtimeAvSyncInputSegmentOptions final {
    std::string prefix;
    MediaRealtimeAvSyncInputSources sources;
    std::optional<MediaVideoSourceBranchOptions> decodedVideo;
    int releasedVideoStreamIndex = invalidMediaStreamIndex;
    int releasedAudioStreamIndex = invalidMediaStreamIndex;
    MediaEdgeKind releasedVideoEdgeKind = MediaEdgeKind::Unknown;
    MediaEdgeKind releasedAudioEdgeKind = MediaEdgeKind::Unknown;
};

class MediaRealtimeAvSyncInputSegmentBuilder final {
public:
    static ::media::Result<void> connectStartupFrame(
        MediaGraph& graph, const MediaAvSyncInputBindings& bindings,
        std::span<const MediaSourceInputConnection> connections, MediaEndpoint startupFrame);
    static ::media::Result<MediaRealtimeAvSyncInputEndpoints> build(
        MediaGraph& graph,
        const MediaRealtimeAvSyncInputSegmentOptions& options,
        const MediaRealtimeAvSourceRuntimePlan& plan);

private:
    MediaRealtimeAvSyncInputSegmentBuilder() = delete;
};

} // namespace media::ffmpeg::graph
