#include "internal/graph/builder/codec/MediaDecoderInputRetentionOptionCodec.h"
#include "internal/graph/builder/MediaAudioPlanOptionApplier.h"

#include "internal/graph/builder/MediaGraphBuildSupport.h"

#include <optional>
#include <string>

namespace media::ffmpeg::graph {
namespace {

constexpr const char* owner = "MediaAudioPlanOptionApplier";

::media::Result<void> setOption(MediaGraph& graph, MediaNodeId nodeId,
                                const std::string& key, const std::string& value)
{
    return MediaGraphBuildSupport::setNodeOptionChecked(graph, owner, nodeId, key, value);
}

::media::Result<void> setOptional(MediaGraph& graph, MediaNodeId nodeId,
                                  const std::string& key, const std::optional<int>& value)
{
    return value ? setOption(graph, nodeId, key, std::to_string(*value))
                 : ::media::Result<void>::success();
}

::media::Status applyEncoderOptions(MediaGraph& graph, MediaNodeId node,
                                  const MediaResolvedAudioOutputPlan& output)
{
    if (auto status = setOption(graph, node, MediaTranscodeOptionKey::AudioCodec, output.codecName()); !status) return status;
    if (auto status = setOption(graph, node, MediaTranscodeOptionKey::PlannedEncoder, output.encoderName()); !status) return status;
    if (auto status = setOptional(graph, node, MediaTranscodeOptionKey::AudioInitialPaddingSamples, output.initialPaddingSamples()); !status) return status;
    if (auto status = setOption(graph, node, MediaTranscodeOptionKey::AudioRateControl, mediaRateControlModeName(output.rateControl())); !status) return status;
    if (auto status = setOption(graph, node, MediaTranscodeOptionKey::AudioSampleRate, std::to_string(output.sampleRate())); !status) return status;
    if (auto status = setOption(graph, node, MediaTranscodeOptionKey::AudioChannels, std::to_string(output.channels())); !status) return status;
    if (auto status = setOption(graph, node, MediaTranscodeOptionKey::AudioChannelLayout, output.channelLayout()); !status) return status;
    if (auto status = setOption(graph, node, MediaTranscodeOptionKey::AudioSampleFormat, output.sampleFormat()); !status) return status;
    if (auto status = setOption(graph, node, MediaTranscodeOptionKey::AudioProfileId, std::to_string(output.profile().ffmpegProfileId())); !status) return status;
    if (auto status = setOptional(graph, node, MediaTranscodeOptionKey::AudioBitrateKbps, output.bitrateKbps()); !status) return status;
    if (auto status = setOptional(graph, node, MediaTranscodeOptionKey::AudioMinBitrateKbps, output.minBitrateKbps()); !status) return status;
    if (auto status = setOptional(graph, node, MediaTranscodeOptionKey::AudioMaxBitrateKbps, output.maxBitrateKbps()); !status) return status;
    if (auto status = setOptional(graph, node, MediaTranscodeOptionKey::AudioBufferSizeKbits, output.bufferSizeKbits()); !status) return status;
    if (auto status = setOptional(graph, node, MediaTranscodeOptionKey::AudioQuality, output.quality()); !status) return status;
    if (!output.preset().empty()) return setOption(graph, node, MediaTranscodeOptionKey::AudioPreset, output.preset());
    return ::media::Result<void>::success();
}

} // namespace

::media::Result<void> MediaAudioPlanOptionApplier::applySelectedPlan(
    MediaGraph& graph, const MediaAudioEncodeBranchNodes& nodes,
    const MediaAudioPipelinePlan& plan, bool normalizePackets)
{
    if (plan.branchMode != MediaBranchMode::TranscodeFrame || !plan.resolvedOutput ||
        plan.resolvedOutput->branchMode() != MediaBranchMode::TranscodeFrame) {
        return ::media::Result<void>::failure(
            ::media::ErrorInfo::unsupported("MediaAudioPlanOptionApplier requires complete transcode audio plan"));
    }
    if (plan.sourceStreamIndex < 0) {
        return ::media::Result<void>::failure(
            ::media::ErrorInfo::invalidArgument("MediaAudioPlanOptionApplier requires planned audio source stream index"));
    }
    if (normalizePackets) {
        if (auto status = MediaGraphBuildSupport::setPacketNormalizeOptions(
                graph, owner, nodes.packetNormalize, MediaStreamKind::Audio,
                plan.sourceStreamIndex, false); !status) return status;
    }
    if (auto status = setOption(graph, nodes.codecResolver, MediaTranscodeOptionKey::AudioSourceStreamIndex, std::to_string(plan.sourceStreamIndex)); !status) return status;
    if (plan.selectedDecoder && plan.selectedDecoder->preparedInputRetention) {
        auto retained = MediaDecoderInputRetentionOptionCodec::encode(*plan.selectedDecoder->preparedInputRetention);
        if (!retained) return ::media::Status::failure(retained.error());
        for (const auto& [key, value] : retained.value().values()) {
            if (auto status = setOption(graph, nodes.codecResolver, key, value); !status) return status;
        }
        if (auto status = setOption(graph, nodes.codecResolver, MediaTranscodeOptionKey::PlannedDecoder,
                plan.selectedDecoder->name); !status) return status;
    }
    return applyOutputPlan(graph, nodes, *plan.resolvedOutput);
}

::media::Result<void> MediaAudioPlanOptionApplier::applyOutputPlan(
    MediaGraph& graph, const MediaAudioEncodeBranchNodes& nodes,
    const MediaResolvedAudioOutputPlan& output)
{
    if (output.branchMode() != MediaBranchMode::TranscodeFrame)
        return ::media::Result<void>::failure(::media::ErrorInfo::invalidArgument(
            "Audio output options require a resolved frame encoder"));
    if (auto status = applyEncoderOptions(graph, nodes.codecResolver, output); !status) return status;
    if (nodes.encode.isValid()) return applyEncoderOptions(graph, nodes.encode, output);
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
