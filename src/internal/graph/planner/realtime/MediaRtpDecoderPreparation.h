#pragma once

#include "MediaRtpSourceFirstFrameProbe.h"
#include "MediaRealtimeInputPlanner.h"

namespace media::ffmpeg::graph {

struct MediaOpenedRtpDecoder final {
    std::unique_ptr<FFmpegFormatContextBuffer> descriptor;
    CodecParametersPtr parameters;
    CodecResolverDecoderContextBuildResult decoder;
};

class MediaRtpDecoderPreparation final {
public:
    static Result<MediaOpenedRtpDecoder> open(const MediaRealtimeRawInputPlan& raw,
        const MediaVideoSourcePlan& candidate, AVBufferRef* device,
        const MediaPreparationControl& control);

    static Status readRetention(const CodecResolverDecoderContextBuildResult& decoder,
        MediaVideoSourcePlan& candidate, const MediaVideoSourceTiming& timing);

    static Result<MediaRtpSourceDecoderProbeOwner> reserve(const MediaRealtimeRawInputPlan& raw,
        const MediaVideoSourcePlan& candidate, CodecResolverDecoderContextBuildResult decoder,
        std::size_t maximumDatagram, const MediaRtpReorderConfig& reorder,
        MediaSourcePreparationInput input, const MediaPreparationStorageScope& scope);

    static Status inspect(const MediaRtpSourceFirstFrameEvidence& evidence,
        MediaVideoSourcePlan& candidate, const MediaVideoSourceTiming& timing);
};

} // namespace media::ffmpeg::graph
