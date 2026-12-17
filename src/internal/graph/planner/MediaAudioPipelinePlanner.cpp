#include "internal/graph/planner/MediaAudioPipelinePlanner.h"

#include "internal/graph/planner/MediaPipelineAudioSourceProbe.h"
#include "internal/graph/planner/audio/capability/MediaAudioEncoderCapabilityProvider.h"
#include "internal/graph/utils/MediaCodecNameUtils.h"

#include <optional>
#include <string>
#include <utility>
#include <limits>

namespace media::ffmpeg::graph {
namespace {

::media::Result<std::optional<MediaAudioProfile>> requestedProfile(
    const std::string& codecName,
    const std::string& profileName)
{
    if (profileName.empty()) {
        return ::media::Result<std::optional<MediaAudioProfile>>::success(std::nullopt);
    }
    if (canonicalCodecName(codecName) != "aac") {
        return ::media::Result<std::optional<MediaAudioProfile>>::failure(
            ::media::ErrorInfo::unsupported(
                "explicit audio profile is only supported for AAC output"));
    }
    auto profile = MediaAudioProfile::fromCodecProfile(codecName, profileName);
    if (!profile) return ::media::Result<std::optional<MediaAudioProfile>>::failure(profile.error());
    return ::media::Result<std::optional<MediaAudioProfile>>::success(profile.value());
}

MediaResolvedAudioSource resolvedSource(const MediaInputAudioStreamInfo& input)
{
    return MediaResolvedAudioSource{
        canonicalCodecName(input.codecName), input.profile, input.sampleRate, input.channels,
        input.channelLayout, input.sampleFormat, input.bitrateBitsPerSecond};
}

::media::Result<MediaResolvedAudioRequest> resolvedRequest(
    const MediaAudioPipelinePlannerOptions& options,
    const MediaResolvedAudioSource& source)
{
    MediaResolvedAudioRequest request;
    request.codecName = options.requestedCodecName;
    const std::string targetCodec = canonicalCodecName(
        request.codecName.empty()
            ? (options.outputRequirement.codecName
                   ? *options.outputRequirement.codecName
                   : source.codecName)
            : request.codecName);
    auto profile = requestedProfile(targetCodec, options.requestedProfile);
    if (!profile) return ::media::Result<MediaResolvedAudioRequest>::failure(profile.error());
    request.profile = profile.value();
    const bool encoderOnlyRequest = options.rateControl != MediaRateControlMode::Auto ||
        options.requestedBitrateKbps || options.requestedMinBitrateKbps ||
        options.requestedMaxBitrateKbps ||
        options.requestedQuality || !options.requestedPreset.empty();
    const bool formatChange = options.requestedSampleRate || options.requestedChannels;
    if (!request.profile && targetCodec == "aac" &&
        (targetCodec != source.codecName || formatChange || encoderOnlyRequest)) {
        request.profile = MediaAudioProfile::knownAacLow();
    }
    if (!request.profile && targetCodec != "aac") {
        request.profile = MediaAudioProfile::notApplicable();
    }
    request.sampleRate = options.requestedSampleRate;
    request.channels = options.requestedChannels;
    request.rateControl = options.rateControl;
    request.bitrateKbps = options.requestedBitrateKbps;
    request.minBitrateKbps = options.requestedMinBitrateKbps;
    request.maxBitrateKbps = options.requestedMaxBitrateKbps;
    request.quality = options.requestedQuality;
    request.preset = options.requestedPreset;
    return ::media::Result<MediaResolvedAudioRequest>::success(std::move(request));
}

} // namespace

::media::Result<MediaAudioPipelinePlan> MediaAudioPipelinePlanner::planFileAudio(
    const std::string& inputPath,
    const MediaAudioPipelinePlannerOptions& options)
{
    if (options.streamSet == MediaTranscodeStreamSet::VideoOnly) {
        MediaAudioPipelinePlan plan;
        plan.branchMode = MediaBranchMode::Drop;
        plan.reason = "disabled";
        return ::media::Result<MediaAudioPipelinePlan>::success(std::move(plan));
    }
    auto probe = MediaPipelineAudioSourceProbe::probeFile(inputPath);
    if (!probe) return ::media::Result<MediaAudioPipelinePlan>::failure(probe.error());
    if (!probe.value().found) {
        return ::media::Result<MediaAudioPipelinePlan>::failure(
            ::media::ErrorInfo::invalidArgument("audio is enabled but input audio stream was not found; pass --no-audio to disable audio"));
    }
    const auto profile = MediaAudioProfile::fromCodecProfile(
        probe.value().descriptor.codec.codecName, probe.value().descriptor.codec.profile);
    if (!profile) return ::media::Result<MediaAudioPipelinePlan>::failure(profile.error());
    MediaInputAudioStreamInfo input;
    input.streamIndex = probe.value().streamIndex;
    input.codecName = probe.value().descriptor.codec.codecName;
    input.profile = profile.value();
    input.sampleRate = probe.value().descriptor.audio.sampleRate;
    input.channels = probe.value().descriptor.audio.channels;
    input.channelLayout = probe.value().descriptor.audio.channelLayout;
    input.sampleFormat = probe.value().descriptor.audio.sampleFormat;
    input.bitrateBitsPerSecond = probe.value().descriptor.codec.bitrate;
    if (probe.value().maximumAccessUnitSamples > 0) {
        input.maximumAccessUnitSamples =
            probe.value().maximumAccessUnitSamples;
    }
    return planKnownAudio(input, options);
}

::media::Result<MediaAudioPipelinePlan> MediaAudioPipelinePlanner::planKnownAudio(
    const MediaInputAudioStreamInfo& inputInfo,
    const MediaAudioPipelinePlannerOptions& options)
{
    MediaAudioPipelinePlan plan;
    if (options.streamSet == MediaTranscodeStreamSet::VideoOnly) {
        plan.branchMode = MediaBranchMode::Drop;
        plan.reason = "disabled";
        return ::media::Result<MediaAudioPipelinePlan>::success(std::move(plan));
    }
    if (inputInfo.streamIndex < 0 || inputInfo.codecName.empty()) {
        return ::media::Result<MediaAudioPipelinePlan>::failure(
            ::media::ErrorInfo::invalidArgument("planKnownAudio requires stream index and codec"));
    }
    const MediaResolvedAudioSource source = resolvedSource(inputInfo);
    auto request = resolvedRequest(options, source);
    if (!request) return ::media::Result<MediaAudioPipelinePlan>::failure(request.error());
    auto target = MediaResolvedAudioTargetDecision::create(
        source, request.value(), options.outputRequirement);
    if (!target) return ::media::Result<MediaAudioPipelinePlan>::failure(target.error());
    std::optional<MediaSelectedAudioEncoder> encoder;
    if (target.value().branchMode() == MediaBranchMode::TranscodeFrame) {
        const auto& decision = target.value();
        const bool probeRate = options.outputRequirement.requireFrameTranscode &&
            decision.codecName() == "aac" &&
            decision.rateControl() == MediaRateControlMode::Auto && !decision.bitrateKbps() &&
            !decision.minBitrateKbps() && !decision.maxBitrateKbps() && !decision.quality() &&
            decision.preset().empty();
        auto selected = MediaAudioEncoderCapabilityProvider::verify(
            decision, probeRate ? AudioBitrateSource::EncoderReadback : AudioBitrateSource::Target);
        if (!selected) return ::media::Result<MediaAudioPipelinePlan>::failure(selected.error());
        encoder = std::move(selected).value();
    }
    auto output = MediaResolvedAudioOutputPlan::create(
        target.value(), encoder,
        target.value().branchMode() == MediaBranchMode::CopyPacket
            ? inputInfo.maximumAccessUnitSamples
            : std::nullopt);
    if (!output) return ::media::Result<MediaAudioPipelinePlan>::failure(output.error());

    std::optional<MediaSelectedAudioResampler> resampler;
    auto geometry = inputInfo.suppliedFrames;
    if (inputInfo.selectedDecoder) {
        if (geometry) return ::media::Result<MediaAudioPipelinePlan>::failure(
            ::media::ErrorInfo::invalidArgument("audio input declares both supplied and decoded frames"));
        geometry = MediaAudioFrameGeometry::fromDecoder(*inputInfo.selectedDecoder);
    }
    if (output.value().branchMode() == MediaBranchMode::TranscodeFrame && geometry) {
        auto verified = MediaAudioResamplerCapabilityProvider::verify(*geometry, output.value());
        if (!verified) return ::media::Result<MediaAudioPipelinePlan>::failure(verified.error());
        resampler = std::move(verified).value();
    }
    auto sourcePlan = planSourceForOutput(inputInfo, output.value(), resampler);
    if (!sourcePlan) return sourcePlan;
    plan = std::move(sourcePlan).value();
    plan.reason = plan.branchMode == MediaBranchMode::CopyPacket
        ? "copy_source_matches_resolved_output"
        : (options.outputRequirement.requireFrameTranscode
               ? "transcode_required_by_output_frame_contract"
               : "transcode_source_differs_from_resolved_output");
    if (plan.branchMode == MediaBranchMode::TranscodeFrame) {
        if (!encoder || !encoder->preparedEmission) {
            return ::media::Result<MediaAudioPipelinePlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "audio transcode plan lacks opened encoder emission readback"));
        }
        plan.preparedEmission = encoder->preparedEmission;
    }
    return ::media::Result<MediaAudioPipelinePlan>::success(std::move(plan));
}

::media::Result<MediaAudioPipelinePlan> MediaAudioPipelinePlanner::planSourceForOutput(
    const MediaInputAudioStreamInfo& inputInfo, const MediaResolvedAudioOutputPlan& output,
    const std::optional<MediaSelectedAudioResampler>& preparedResampler)
{
    using Result = ::media::Result<MediaAudioPipelinePlan>;
    if (inputInfo.streamIndex < 0 || inputInfo.codecName.empty())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Audio source planning requires the actual input identity"));
    const auto geometry = inputInfo.selectedDecoder
        ? std::optional(MediaAudioFrameGeometry::fromDecoder(*inputInfo.selectedDecoder)) : inputInfo.suppliedFrames;
    const bool needsResampler = output.branchMode() == MediaBranchMode::TranscodeFrame && geometry;
    if (preparedResampler.has_value() != needsResampler ||
        (preparedResampler && (preparedResampler->inputSampleRate != geometry->sampleRate ||
            preparedResampler->outputSampleRate != output.sampleRate() ||
            preparedResampler->maximumInputBlockSamples != geometry->maximumBlockSamples ||
            preparedResampler->maximumOutputBlockSamples <= 0)))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Audio source binding differs from its prepared resampler facts"));
    MediaAudioPipelinePlan plan;
    plan.enabled = true;
    plan.sourceStreamIndex = inputInfo.streamIndex;
    plan.sourceCodecName = canonicalCodecName(inputInfo.codecName);
    plan.branchMode = output.branchMode();
    plan.monotonicPacketTimestamps = plan.branchMode == MediaBranchMode::CopyPacket;
    plan.resolvedOutput = output;
    if (plan.branchMode == MediaBranchMode::CopyPacket)
        plan.maximumAccessUnitSamples = inputInfo.maximumAccessUnitSamples;
    if (needsResampler) {
        plan.suppliedFrames = inputInfo.suppliedFrames;
        plan.selectedDecoder = inputInfo.selectedDecoder;
        plan.selectedResampler = preparedResampler;
    }
    return Result::success(std::move(plan));
}

} // namespace media::ffmpeg::graph
