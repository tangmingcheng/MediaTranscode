#include "internal/graph/planner/realtime/MediaCaptureStartupRetentionPlanner.h"

#include "internal/graph/planner/avsync/MediaAvSyncStartupPolicyPlanner.h"
#include "internal/graph/runtime/capture/MediaCaptureInput.h"

namespace media::ffmpeg::graph {

::media::Result<MediaPreparedInputRetentionPlan> planCaptureStartupRetention(
    const MediaCaptureInputFacts& capture, const MediaPreparedInputPayloadEnvelope& payload)
{
    using Result = ::media::Result<MediaPreparedInputRetentionPlan>;
    const auto* video = payload.find(MediaStreamKind::Video);
    const auto* audio = payload.find(MediaStreamKind::Audio);
    if (payload.source != MediaPreparedInputPayloadSource::CaptureFrame ||
        !capture.audio || !video || !audio)
        return Result::failure(ErrorInfo::notInitialized("capture startup needs negotiated video and PCM payload bounds"));
    auto policy = MediaAvSyncStartupPolicyPlanner::prepare(MediaTranscodeStreamSet::AudioVideo,
        MediaVideoStartupReadiness::IntervalCoverage, std::nullopt);
    if (!policy) return Result::failure(policy.error());
    const auto& startup = policy.value();
    if (!startup.maximumWaitNs || !startup.prerollNs || !startup.maximumInitialSkewNs)
        return Result::failure(ErrorInfo::notInitialized("capture startup lacks its common-window policy"));
    // Selection requires coverage from the earlier candidate through the later
    // candidate plus preroll. Keep a boundary unit on each track for rounding.
    auto coverage = startup.prerollNs->checkedAdd(*startup.maximumInitialSkewNs);
    if (!coverage) return Result::failure(coverage.error());
    auto pictures = MediaPreparedInputRetentionPlanner::planStream(coverage.value(),
        {capture.frameRate.num, capture.frameRate.den}, 1, *video, "capture-picture-interval");
    if (!pictures) return Result::failure(pictures.error());
    auto blocks = MediaPreparedInputRetentionPlanner::planStream(coverage.value(),
        {capture.audio->sampleRate, capture.audio->periodSamples}, 1, *audio, "capture-pcm-period");
    if (!blocks) return Result::failure(blocks.error());
    return Result::success({*startup.maximumWaitNs, std::move(pictures).value(), std::move(blocks).value()});
}

} // namespace media::ffmpeg::graph
