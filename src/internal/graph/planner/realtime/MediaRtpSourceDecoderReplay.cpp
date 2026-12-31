#include "MediaRtpSourceFirstFrameProbe.h"
#include "MediaVideoDecoderReplay.h"

namespace media::ffmpeg::graph {
namespace {
MediaVideoDecoderReplay replayFor(MediaRtpSourceFirstFrameEvidence& evidence)
{
    return {evidence.storage, evidence.decoder, evidence.firstFrame, evidence.frameContract,
        evidence.maximumAccessUnitBytes, evidence.decoderStorage, [&evidence] {
            evidence.identityProbe.reset();
            evidence.decoderMayHavePendingOutput = false;
        }};
}
} // namespace

Status MediaRtpSourceFirstFrameProbe::restartDecoder(
    MediaRtpSourceFirstFrameEvidence& evidence, const FFmpegInputStreamSnapshot& source,
    const MediaVideoSourcePlan& plan, const MediaPreparationControl& control)
{
    return replayFor(evidence).restart(source, plan, control);
}

::media::Result<std::shared_ptr<MediaPreparedVideoDecoder>>
MediaRtpSourceFirstFrameProbe::prepareReplay(MediaRtpSourceFirstFrameEvidence evidence,
    const FFmpegInputStreamSnapshot& source, const MediaVideoSourcePlan& plan,
    const MediaPreparationControl& control)
{
    using Result = ::media::Result<std::shared_ptr<MediaPreparedVideoDecoder>>;
    if (evidence.disposition != MediaRtpSourceFirstFrameDisposition::FirstFrame || !evidence.firstFrame)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "RTP replay handoff requires validated first-frame evidence"));
    return replayFor(evidence).prepare(source, plan, control);
}

} // namespace media::ffmpeg::graph
