#include "MediaRealtimeTsInputPlanner.h"
#include "MediaRealtimeAvSyncAssemblyPlan.h"
#include "internal/graph/planner/avsync/MediaAvSyncStartupPolicyPlanner.h"

#include <limits>
#include <type_traits>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

::media::Result<std::int64_t> planMpegTsMaximumPcrGap27Mhz(
    const MediaRealtimeRtpTranscodeRequest& request)
{
    if (!request.input.mpegTsClock.maximumPcrGap) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::notInitialized(
                "MPEG-TS maximum PCR gap was not validated"));
    }
    constexpr std::int64_t NanosecondsPerMicrosecond = 1'000;
    constexpr std::int64_t PcrTicksPerMicrosecond = 27;
    const std::int64_t nanoseconds =
        request.input.mpegTsClock.maximumPcrGap->nanoseconds();
    if (nanoseconds <= 0 || nanoseconds % NanosecondsPerMicrosecond != 0) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MPEG-TS maximum PCR gap must be positive and exactly representable at 27 MHz"));
    }
    const std::int64_t microseconds = nanoseconds / NanosecondsPerMicrosecond;
    if (microseconds > std::numeric_limits<std::int64_t>::max() /
            PcrTicksPerMicrosecond) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MPEG-TS maximum PCR gap exceeds the 27 MHz policy range"));
    }
    return ::media::Result<std::int64_t>::success(
        microseconds * PcrTicksPerMicrosecond);
}

::media::Result<MediaPreparedInputRetentionPlan> planMpegTsRetention(
    const MediaTsSelectedProgramPlan& program,
    MediaRunningTime window,
    const MediaPreparedInputPayloadEnvelope& payload,
    const MediaPreparedInputRetentionPlan* replay)
{
    using Result = ::media::Result<MediaPreparedInputRetentionPlan>;
    const auto stream = [&](MediaStreamKind kind, const MediaTsPacketDurationEvidence& evidence,
                            std::size_t replayUnits) {
        using Stream = ::media::Result<MediaPreparedInputRetentionStream>;
        auto rate = evidence.packetRate();
        if (!rate) return Stream::failure(rate.error());
        const auto* bound = payload.find(kind);
        if (!bound) return Stream::failure(
            ErrorInfo::notInitialized("MPEG-TS retention lacks the selected PES payload bound"));
        return MediaPreparedInputRetentionPlanner::planStream(window, rate.value(), replayUnits,
            *bound, replay ? "selected-PES-duration-and-clock-replay" : "selected-PES-duration-and-PCR-pair");
    };
    return std::visit([&](const auto& selected) -> Result {
        auto video = stream(MediaStreamKind::Video, selected.videoPacketDuration,
            replay ? replay->video.maximumUnits : 0);
        if (!video) return Result::failure(video.error());
        MediaPreparedInputRetentionPlan plan{window, std::move(video).value(), {}};
        if constexpr (requires { selected.audioPacketDuration; }) {
            if (replay && !replay->audio) return Result::failure(
                ErrorInfo::notInitialized("MPEG-TS audio replay bound missing"));
            auto audio = stream(MediaStreamKind::Audio, selected.audioPacketDuration,
                replay ? replay->audio->maximumUnits : 0);
            if (!audio) return Result::failure(audio.error());
            plan.audio = std::move(audio).value();
        }
        return Result::success(std::move(plan));
    }, program);
}

} // namespace

Result<MediaRealtimeTsInputPolicy> MediaRealtimeTsInputPlanner::policy(
    const MediaRealtimeRtpTranscodeRequest& request)
{
    using Policy = Result<MediaRealtimeTsInputPolicy>;
    if (!request.input.probeSizeBytes || *request.input.probeSizeBytes <= 0 ||
        !request.parameters.execution.streamSet)
        return Policy::failure(ErrorInfo::invalidArgument("TS input requires a probe window and stream set"));
    constexpr std::size_t packetSize = 188;
    constexpr std::uint64_t maximumRegressionBytes = 1024 * 1024;
    const auto probeBytes = static_cast<std::uint64_t>(*request.input.probeSizeBytes);
    auto capacity = MediaRealtimeTsInputPolicy::minimumEvidenceCapacity(
        packetSize, probeBytes, maximumRegressionBytes);
    if (!capacity) return Policy::failure(capacity.error());
    return MediaRealtimeTsInputPolicy::create(packetSize, probeBytes, maximumRegressionBytes,
        capacity.value(), request.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo ? 2 : 1);
}

Result<MediaRealtimeTsInputProducts> MediaRealtimeTsInputPlanner::plan(
    const MediaRealtimeRtpTranscodeRequest& options, const MediaTsSelectedProgramPlan& program,
    std::uint64_t maximumVideoPacketBytes, std::optional<std::uint64_t> maximumAudioPacketBytes)
{
    using PlanResult = Result<MediaRealtimeTsInputProducts>;
    auto inputPolicy = policy(options);
    if (!inputPolicy) return PlanResult::failure(inputPolicy.error());
    auto maximumPcrGap27Mhz = planMpegTsMaximumPcrGap27Mhz(options);
    if (!maximumPcrGap27Mhz) return PlanResult::failure(maximumPcrGap27Mhz.error());
    const bool expectsAudioVideo = options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo;
    if (expectsAudioVideo != std::holds_alternative<MediaTsAudioVideoSelectedProgramPlan>(program))
        return PlanResult::failure(ErrorInfo::invalidArgument("MPEG-TS selected program stream set conflicts with request"));
    MediaPreparedInputPayloadEnvelope inputPayload{
        MediaPreparedInputPayloadSource::MpegTsPesPacket,
        1,
        "av_read_frame-produces-at-most-one-selected-PES-packet-per-successful-call",
        {{MediaStreamKind::Video, maximumVideoPacketBytes,
          "prepared-mpegts-video-PES-retention-bound"}}};
    if (expectsAudioVideo) {
        if (!maximumAudioPacketBytes) return PlanResult::failure(
            ErrorInfo::notInitialized("MPEG-TS retention requires planned audio bounds"));
        inputPayload.streams.push_back({MediaStreamKind::Audio, *maximumAudioPacketBytes,
            "prepared-mpegts-audio-PES-retention-bound"});
    }
    if (auto status = inputPayload.validate(); !status) return PlanResult::failure(status.error());
    // A discontinuity can precede the first valid PCR by one full gap.
    // The tracker needs another PCR to lock. The triggering packet has
    // its own completion credit in the prepared input envelope.
    const auto gap = *options.input.mpegTsClock.maximumPcrGap;
    auto window = gap.checkedAdd(gap);
    if (!window) return PlanResult::failure(window.error());
    auto acquiring = planMpegTsRetention(program, window.value(), inputPayload, nullptr);
    if (!acquiring) return PlanResult::failure(acquiring.error());
    const auto& video = acquiring.value().video;
    const auto& audio = acquiring.value().audio;
    using Ts = MediaRealtimeTsInputPlan;
    Ts::Retention retention = audio
        ? Ts::Retention{Ts::AudioVideoRetention(video.maximumUnits, audio->maximumUnits,
              video.maximumBytes, audio->maximumBytes, video.maximumUnitBytes, audio->maximumUnitBytes)}
        : Ts::Retention{Ts::VideoOnlyRetention(video.maximumUnits, video.maximumBytes, video.maximumUnitBytes)};
    if (expectsAudioVideo) {
        auto startup = MediaAvSyncStartupPolicyPlanner::planInputPreflight(options);
        if (!startup) return PlanResult::failure(startup.error());
        if (!startup.value().maximumWaitNs)
            return PlanResult::failure(ErrorInfo::notInitialized("MPEG-TS startup lacks its acquisition window"));
        auto combined = planMpegTsRetention(program, *startup.value().maximumWaitNs,
            inputPayload, &acquiring.value());
        if (!combined) return PlanResult::failure(combined.error());
        acquiring = std::move(combined);
    }
    auto ts = MediaRealtimeTsInputPlan::create(std::move(inputPolicy).value(), program,
        maximumPcrGap27Mhz.value(), std::move(retention), MediaFirstLockedSourceGeneration, 0);
    if (!ts) return PlanResult::failure(ts.error());
    return PlanResult::success({std::move(ts).value(), std::move(inputPayload), std::move(acquiring).value()});
}

Result<MediaInputVideoStreamInfo> MediaRealtimeTsInputPlanner::videoStream(
    const FFmpegInputStreamSnapshot& video, const MediaTsPacketDurationEvidence& evidence)
{
    if (evidence.streamIndex != video.index)
        return Result<MediaInputVideoStreamInfo>::failure(ErrorInfo::invalidArgument(
            "MPEG-TS packet-duration evidence belongs to a different video stream"));
    MediaInputVideoStreamInfo stream;
    stream.streamIndex = video.index;
    stream.codecName = video.format.codec.codecName;
    stream.width = video.format.video.size.width;
    stream.sampleAspectRatio = video.format.video.sampleAspectRatio;
    stream.height = video.format.video.size.height;
    stream.bitrateBitsPerSecond = video.format.codec.bitrate;
    auto videoParameters = video.cloneCodecParameters();
    if (!videoParameters) return Result<MediaInputVideoStreamInfo>::failure(videoParameters.error());
    stream.sourceColorRange = videoParameters.value()->color_range;
    stream.frameRate = video.format.video.frameRate;
    if (!stream.frameRate.isKnown()) {
        auto rate = evidence.packetRate();
        if (!rate) return Result<MediaInputVideoStreamInfo>::failure(rate.error());
        stream.frameRate = rate.value();
    }
    return Result<MediaInputVideoStreamInfo>::success(std::move(stream));
}

} // namespace media::ffmpeg::graph
