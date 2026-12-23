#pragma once

#include "internal/graph/builder/codec/CodecResolverDecoderContextBuilder.h"
#include "internal/graph/planner/video/MediaVideoSourcePlan.h"

namespace media::ffmpeg::graph {

class MediaVideoDecoderProbe final {
public:
    static Status readRetention(const CodecResolverDecoderContextBuildResult& decoder,
        MediaVideoSourcePlan& candidate, const MediaVideoSourceTiming& timing);

    static Status validateFirstFrame(const MediaVideoSourcePlan& source, MediaRational sampleAspectRatio,
        const CodecResolverDecoderContextBuildResult& decoder, const AVFrame& frame);

    static Status inspect(const CodecResolverDecoderContextBuildResult& decoder, const AVFrame* firstFrame,
        MediaVideoSourcePlan& candidate, const MediaVideoSourceTiming& timing);
};

} // namespace media::ffmpeg::graph
