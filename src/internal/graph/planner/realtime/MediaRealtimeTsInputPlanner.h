#pragma once

#include "MediaRealtimeInputPlanningProducts.h"
#include "internal/graph/planner/MediaPipelinePlanner.h"
#include "internal/graph/runtime/buffer/FFmpegInputStreamSnapshot.h"
#include "MediaRealtimeRtpTranscodeRequest.h"
#include "MediaPreparedInputRetentionPlan.h"

namespace media::ffmpeg::graph {

struct MediaRealtimeTsInputProducts final {
    MediaRealtimeTsInputPlan demux;
    MediaPreparedInputPayloadEnvelope payload;
    MediaPreparedInputRetentionPlan retention;
};

class MediaRealtimeTsInputPlanner final {
public:
    static Result<MediaInputVideoStreamInfo> videoStream(const FFmpegInputStreamSnapshot& video,
        const MediaTsPacketDurationEvidence& evidence);
    static Result<MediaRealtimeTsInputPolicy> policy(const MediaRealtimeRtpTranscodeRequest& request);
    static Result<MediaRealtimeTsInputProducts> plan(
        const MediaRealtimeRtpTranscodeRequest& request, const MediaTsSelectedProgramPlan& program,
        std::uint64_t maximumVideoPacketBytes, std::optional<std::uint64_t> maximumAudioPacketBytes);
};

} // namespace media::ffmpeg::graph
