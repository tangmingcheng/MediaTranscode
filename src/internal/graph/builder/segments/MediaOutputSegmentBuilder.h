#pragma once
#include "internal/graph/planner/realtime/MediaRtspPublicationPlan.h"

#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/builder/MediaEncodedBranchEndpoints.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/model/MediaMuxSessionKind.h"
#include "internal/graph/model/MediaRealtimeEdgePolicySet.h"
#include "internal/graph/model/MediaOutputResourceKind.h"
#include "media_transcode/Result.h"

#include <string>
#include <optional>

namespace media::ffmpeg::graph {

struct FileOutputSegmentOptions {
    std::string prefix = "output.file";
    std::string outputUrl;
    std::string outputFormat;
    std::optional<MediaOutputResourceKind> outputResourceKind;
    bool expectVideo = false;
    bool expectAudio = false;
    std::optional<MediaMuxSessionKind> muxSessionKind;
    MediaEdgePolicy resourceEdge;
};

struct FileOutputSegment {
    MediaNodeId fileOutput = MediaNodeId::invalid();
    MediaNodeId mux = MediaNodeId::invalid();
};

class MediaOutputSegmentBuilder final {
public:
    static ::media::Result<FileOutputSegment> buildFileMuxOutput(MediaGraph& graph,
                                                                 const FileOutputSegmentOptions& options);

    static ::media::Result<FileOutputSegment> buildRtspPublication(MediaGraph& graph, const std::string& prefix,
                                                const MediaRtspPublicationPlan& publication, const MediaEncodedBranchEndpoints& video,
                                                const MediaEncodedBranchEndpoints* audio,
                                                const MediaRealtimeEdgePolicySet& edges);

    static ::media::Status connectTrack(MediaGraph& graph, MediaNodeId mux,
                                        const MediaEncodedBranchEndpoints& track,
                                        const std::string& label,
                                        const MediaEdgePolicy& metadata,
                                        const MediaEdgePolicy& packets);

private:
    MediaOutputSegmentBuilder() = default;
};

} // namespace media::ffmpeg::graph
