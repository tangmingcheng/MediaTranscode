#include "internal/graph/runtime/validation/MediaAvCommonCoreShapeValidator.h"

#include "internal/graph/nodes/MediaRequiredNodeOptions.h"
#include "internal/graph/model/MediaVideoDecodeLineageProduct.h"
#include "internal/graph/sync/lineage/MediaVideoLineageStagePreparation.h"
#include "internal/graph/nodes/video/MediaVideoFilterExecutionPlanCodec.h"
#include "internal/graph/runtime/validation/MediaGraphShapeQuery.h"
#include "internal/graph/nodes/sync/MediaAvSyncSourceClockModeNodeOptionCodec.h"
#include "internal/graph/runtime/validation/MediaAvSyncGraphShape.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace media::ffmpeg::graph {
namespace {

struct GroupOptionContract final {
    MediaNodeKind kind;
    std::string_view key;
};

constexpr std::array GroupContracts{
    GroupOptionContract{
        MediaNodeKind::RtpControlOutput,
        "rtp.sync_group"},
    GroupOptionContract{
        MediaNodeKind::RawRtpInput,
        "rtp.sync_group"},
    GroupOptionContract{
        MediaNodeKind::AvOutputScheduler,
        "av_scheduler.sync_group"},
    GroupOptionContract{
        MediaNodeKind::PlaybackEpochBinder,
        "playback_epoch_binder.sync_group"},
    GroupOptionContract{
        MediaNodeKind::AvStartupClock,
        "av_startup_clock.sync_group"},
    GroupOptionContract{
        MediaNodeKind::ActivatedStartupReleaseSequencer,
        "activated_startup_release_sequencer.sync_group"},
    GroupOptionContract{
        MediaNodeKind::AvBoundReleaseExtractor,
        "av_bound_release_extractor.sync_group"},
    GroupOptionContract{
        MediaNodeKind::RtpPacketClockBinder,
        "rtp_clock_binder.sync_group"},
    GroupOptionContract{
        MediaNodeKind::DemuxPacketClockBinder,
        "demux_clock_binder.sync_group"},
    GroupOptionContract{
        MediaNodeKind::LockedPacketGate,
        "locked_packet_gate.sync_group"},
    GroupOptionContract{
        MediaNodeKind::CanonicalInput,
        "canonical_input.sync_group"},
    GroupOptionContract{
        MediaNodeKind::AvStartupCoordinator,
        "av_startup.sync_group"},
    GroupOptionContract{
        MediaNodeKind::AudioDriftController,
        "audio_drift_controller.sync_group"},
    GroupOptionContract{
        MediaNodeKind::EncodedAudioCanonicalizer,
        "audio_canonicalizer.sync_group"}};

const GroupOptionContract* findContract(
    MediaNodeKind kind,
    std::string_view key) noexcept
{
    for (const auto& contract : GroupContracts) {
        if (contract.kind == kind && contract.key == key) {
            return &contract;
        }
    }
    return nullptr;
}

::media::Status validateGroupReferences(
    const MediaGraph& graph,
    const MediaAvDomainValidationView& binding)
{
    constexpr std::string_view Suffix = ".sync_group";
    for (const auto& contract : GroupContracts) {
        for (const MediaNode& node : graph.nodes()) {
            if (!binding.contains(node.id)) continue;
            if (node.kind != contract.kind) continue;
            auto group = requiredNodeOption(
                &node.options,
                "MediaAvCommonCoreShapeValidator",
                contract.key.data());
            if (!group) {
                return ::media::Status::failure(group.error());
            }
            if (group.value() != binding.groupKey.value()) {
                return ::media::Status::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "Synchronized node group conflicts with its runtime binding"));
            }
        }
    }
    for (const MediaNode& node : graph.nodes()) {
        if (!binding.contains(node.id)) continue;
        for (const auto& [key, value] : node.options.values()) {
            if (!key.ends_with(Suffix)) continue;
            if (!findContract(node.kind, key) || value.empty()) {
                return ::media::Status::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "Synchronized graph contains an unsupported group consumer"));
            }
        }
    }
    return ::media::Status::success();
}

::media::Status validateStartupSourceMode(
    const MediaAvSyncGraphShape& shape,
    const MediaAvDomainValidationView& binding)
{
    if (!binding.plan.sourceClockMode) {
        return ::media::Status::failure(
            ::media::ErrorInfo::notInitialized(
                "A/V common core requires its planner source-clock mode"));
    }
    const auto nodes =
        shape.nodes(MediaNodeKind::AvStartupCoordinator);
    if (nodes.size() != 1) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V common core requires one startup coordinator"));
    }
    if (!binding.plan.members ||
        !MediaGraphShapeQuery::matchesStreamSetOption(nodes.front()->options,
            "av_startup.members", *binding.plan.members))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Startup coordinator members differ from its planner binding"));
    auto encoded = requiredNodeOption(
        &nodes.front()->options,
        "MediaAvStartupCoordinatorNode",
        "av_startup.source_clock_mode");
    if (!encoded) {
        return ::media::Status::failure(encoded.error());
    }
    auto decoded =
        MediaAvSyncSourceClockModeNodeOptionCodec::decode(
            encoded.value());
    if (!decoded) {
        return ::media::Status::failure(decoded.error());
    }
    if (decoded.value() != *binding.plan.sourceClockMode) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "Startup coordinator source clock conflicts with its planner binding"));
    }
    return ::media::Status::success();
}

::media::Status validateReleasedAudioBranch(
    const MediaAvSyncGraphShape& shape,
    const MediaAvDomainValidationView& binding)
{
    const auto nodes = shape.nodes(MediaNodeKind::AvBoundReleaseExtractor);
    if (nodes.size() != 1) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V common core requires one bound release extractor"));
    }
    auto encoded = requiredNodeOption(
        &nodes.front()->options,
        "MediaAvBoundReleaseExtractorNode",
        "av_bound_release_extractor.audio_branch_mode");
    if (!encoded) return ::media::Status::failure(encoded.error());
    MediaBranchMode mode = MediaBranchMode::Drop;
    if (!parseMediaBranchMode(encoded.value(), mode)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V release extractor audio branch mode is invalid"));
    }
    const auto expected = binding.plan.members == MediaTranscodeStreamSet::VideoOnly
        ? MediaBranchMode::Drop : binding.audioExecutionProduct ==
                MediaSynchronizedAudioExecutionProduct::PacketCopy
            ? MediaBranchMode::CopyPacket
            : MediaBranchMode::TranscodeFrame;
    if (mode != expected) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V release extractor audio branch conflicts with its runtime binding"));
    }
    return ::media::Status::success();
}

// A display observes a credited hardware source. It is never a second
// consumer of the atomic startup-release or preparation publication.
::media::Status validatePresentation(const MediaGraph& graph, const MediaAvSyncGraphShape& shape,
    const MediaAvDomainValidationView& binding, const MediaAvPresentationRegistration& display)
{
    const auto invalid = [](const char* message) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(message));
    };
    const auto* source = graph.findNode(display.frameSource);
    if (!source || !binding.contains(display.frameSource) || !display.portCount)
        return invalid("A/V display requires an owned frame producer and display sinks");
    const auto hasFrameBranch = [&](const MediaNode& producer, const MediaNode& consumer,
                                    const MediaEdgePolicy& policy, std::size_t siblings) {
        const auto* output = producer.findOutputPort("frame");
        const auto* input = consumer.findInputPort("frame");
        if (!MediaGraphShapeQuery::validPort(output, MediaPortDirection::Output,
                MediaStreamKind::Video, MediaEdgeKind::RawFrame, MediaPayloadKind::Frame) ||
            !MediaGraphShapeQuery::validPort(input, MediaPortDirection::Input,
                MediaStreamKind::Video, MediaEdgeKind::RawFrame, MediaPayloadKind::Frame)) return false;
        const auto* edge = MediaGraphShapeQuery::singleIncomingEdge(graph, input->id);
        if (!edge || edge->from.nodeId != producer.id || edge->from.portId != output->id ||
            edge->policy != policy) return false;
        const auto count = std::count_if(graph.edges().begin(), graph.edges().end(),
            [&](const MediaEdge& candidate) { return candidate.from.portId == output->id; });
        return count > 0 && static_cast<std::size_t>(count - 1) == siblings;
    };
    const auto& frame = binding.edgePolicies.synchronizedVideoFrame;
    const bool captured = binding.plan.sourceClockMode == MediaAvSyncSourceClockMode::CaptureMonotonic;
    if (captured) {
        if (source->kind != MediaNodeKind::HardwareTransfer || source->options.value("transfer.direction") != "none")
            return invalid("Capture preview requires the unmodified released hardware frame");
    } else {
        if (source->kind != MediaNodeKind::VideoFilter)
            return invalid("Packet preview requires a source isolation filter");
        auto isolation = MediaVideoFilterExecutionPlanCodec::decode(source->options);
        if (!isolation) return ::media::Status::failure(isolation.error());
        const auto requiredProduct = binding.plan.startup.videoReadiness ==
            MediaVideoStartupReadiness::AccessUnitPresentationSpan
            ? MediaVideoFrameLineageProduct::SourceDisplayPoint : MediaVideoFrameLineageProduct::CanonicalInterval;
        if (isolation.value().frameProduct != requiredProduct ||
            isolation.value().timing != MediaVideoFilterTimingAuthority::SourceFrame ||
            isolation.value().output.allocation != MediaVideoFilterAllocation::IndependentOutputPool ||
            isolation.value().output.completion != MediaVideoFilterCompletion::SynchronousOnReturn)
            return invalid("Packet preview requires completed independent source frames");
        const auto decoders = shape.nodes(MediaNodeKind::VideoDecode);
        if (decoders.size() != 1 || source->inputPorts.size() != 1 || source->outputPorts.size() != 1 ||
            !hasFrameBranch(*decoders.front(), *source, frame, 0))
            return invalid("Packet preview must exclusively consume its own synchronized decoder frame");
    }
    const auto downstream = shape.nodes(captured ? MediaNodeKind::VideoFrameRate : MediaNodeKind::HardwareTransfer);
    if (downstream.size() != 1 || !hasFrameBranch(*source, *downstream.front(), frame, display.portCount))
        return invalid("A/V preview must preserve exactly one synchronized network branch");
    for (const auto* sink : shape.nodes(MediaNodeKind::VideoPresentation)) {
        if (sink->inputPorts.size() != 1 || !sink->outputPorts.empty() ||
            !hasFrameBranch(*source, *sink, display.frameEdge, display.portCount))
            return invalid("A/V display differs from its planned independent frame edge");
    }
    return ::media::Status::success();
}

::media::Status validateFrameRateInput(
    const MediaAvSyncGraphShape& shape, const MediaAvDomainValidationView& binding)
{
    const auto grid = prepareMediaVideoDisplayGrid(*shape.nodes(MediaNodeKind::VideoFrameRate).front());
    if (!grid) return ::media::Status::failure(grid.error());
    const bool coded = binding.plan.startup.videoReadiness ==
        MediaVideoStartupReadiness::AccessUnitPresentationSpan;
    if (coded != grid.value().has_value())
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Frame-rate input differs from planned video startup readiness"));
    if (!coded) return ::media::Status::success();
    const auto decoders = shape.nodes(MediaNodeKind::VideoDecode);
    if (!std::holds_alternative<MediaAvSharedSourceOutputDomainBinding>(binding.role) ||
        !binding.plan.rtpInput || binding.plan.sourceClockMode != MediaAvSyncSourceClockMode::RtpSenderReports ||
        grid.value()->outputIdentity != binding.groupKey.value() ||
        grid.value()->inputClockRate != binding.plan.rtpInput->videoInput.clockRate ||
        decoders.size() != 1 ||
        decoders.front()->options.value("video.lineage.decoder_product") !=
            mediaVideoDecodeLineageProductName(MediaVideoDecodeLineageProduct::SourceAccessUnit) ||
        decoders.front()->options.value("video.lineage.decoder_copy_opaque") != "1")
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "RTP display grid requires its exact decoder, clock and output domain"));
    return ::media::Status::success();
}
} // namespace

::media::Status MediaAvCommonCoreShapeValidator::validate(
    const MediaGraph& graph,
    const MediaAvDomainValidationView& binding)
{
    const MediaAvSyncGraphShape shape(graph, binding.members);
    const bool sourceDomain = std::holds_alternative<MediaAvSourceDomainBinding>(binding.role);
    const bool outputDomain = std::holds_alternative<MediaAvOutputDomainBinding>(binding.role);
    const bool hasAudio = binding.plan.members == MediaTranscodeStreamSet::AudioVideo;
    if (!hasAudio && (!sourceDomain || binding.plan.members != MediaTranscodeStreamSet::VideoOnly))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Single-member synchronization requires a video source domain"));
    if (!outputDomain && !binding.plan.startup.videoReadiness)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Source domain requires explicit video startup readiness"));
    const bool frameRateStage = !outputDomain &&
        mediaVideoStartupUsesFrameRate(binding.plan.startup.videoReadiness);
    const std::size_t sourceCount = outputDomain ? 0u : 1u;
    const std::size_t decoderCount = binding.plan.sourceClockMode == MediaAvSyncSourceClockMode::CaptureMonotonic
        ? 0u : sourceCount;
    const std::size_t outputCount = sourceDomain ? 0u : 1u;
    bool filterActive = false;
    if (sourceDomain) {
        const auto* owner = graph.findNode(std::get<MediaAvSourceDomainBinding>(binding.role).registration.preparationOwner);
        if (!owner) return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Source domain requires its planned preparation owner"));
        auto required = requiredBoolNodeOption(&owner->options,
            "VideoPreparationNode", "pipeline.filter_active");
        if (!required) return ::media::Status::failure(required.error());
        filterActive = required.value();
    } else if (!outputDomain) {
        const auto encoders = shape.nodes(MediaNodeKind::VideoEncode);
        if (encoders.size() != 1) return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Output domain requires exactly one video encoder"));
        auto required = requiredBoolNodeOption(&encoders.front()->options,
            "VideoEncodeNode", "pipeline.filter_active");
        if (!required) return ::media::Status::failure(required.error());
        filterActive = required.value();
    }
    const bool audioTranscode = hasAudio && binding.audioExecutionProduct ==
        MediaSynchronizedAudioExecutionProduct::FrameTranscode;
    const auto* shared = std::get_if<MediaAvSharedSourceOutputDomainBinding>(&binding.role);
    const auto* display = shared && shared->registration.presentation ? &*shared->registration.presentation : nullptr;
    if (display) {
        if (auto status = validatePresentation(graph, shape, binding, *display); !status) return status;
    }
    auto cardinality = shape.requireExact({
        {MediaNodeKind::SourceClockStateFanout, sourceCount,
         "source-clock state fanout"},
        {MediaNodeKind::LockedPacketGate, (hasAudio ? 2u : 1u) * sourceCount, "locked packet gate"},
        {MediaNodeKind::CanonicalInput, ((hasAudio ? 1u : 0u) + (frameRateStage ? 1u : 0u)) * sourceCount, "canonical input"},
        {MediaNodeKind::DecodedVideoStartup, !outputDomain && !frameRateStage ? sourceCount : 0u, "decoded video startup"},
        {MediaNodeKind::AvStartupCoordinator, sourceCount, "startup coordinator"},
        {MediaNodeKind::AvStartupClock, sourceCount, "startup clock"},
        {MediaNodeKind::PlaybackEpochBinder, sourceCount, "playback epoch binder"},
        {MediaNodeKind::ActivatedStartupReleaseSequencer, sourceCount,
         "activated startup release sequencer"},
        {MediaNodeKind::AvBoundReleaseExtractor, sourceCount,
         "bound release extractor"},
        {MediaNodeKind::AudioDriftController, audioTranscode ? sourceCount : 0u,
         "audio drift controller"},
        {MediaNodeKind::AvOutputScheduler, outputCount, "A/V output scheduler"},
        {MediaNodeKind::ScheduledOutputRouter, outputCount,
         "scheduled output router"},
        {MediaNodeKind::CodecResolver, 1, "video codec resolver"},
        {MediaNodeKind::VideoDecode, decoderCount, "video decoder"},
        {MediaNodeKind::HardwareTransfer, sourceCount, "hardware transfer"},
        {MediaNodeKind::VideoPreparation, sourceCount, "video preparation publication"},
        {MediaNodeKind::VideoFrameRate, frameRateStage ? sourceCount : 0u, "video frame-rate controller"},
        {MediaNodeKind::VideoFilter, (filterActive ? sourceCount : 0u) + (display ? decoderCount : 0u),
         "planner-selected video filter"},
        {MediaNodeKind::VideoPresentation, display ? display->portCount : 0u, "video presentation"},
        {MediaNodeKind::VideoEncode, outputCount, "video encoder"},
        {MediaNodeKind::PacketSourceConfig, hasAudio && !audioTranscode ? 1u : 0u,
         "audio packet-copy source config"},
        {MediaNodeKind::AudioCodecResolver, audioTranscode ? 1u : 0u,
         "audio codec resolver"},
        {MediaNodeKind::AudioDecode, audioTranscode ? decoderCount : 0u, "audio decoder"},
        {MediaNodeKind::AudioStartupTrim, audioTranscode ? sourceCount : 0u, "audio startup trim"},
        {MediaNodeKind::AudioResample, audioTranscode ? sourceCount : 0u, "audio resampler"},
        {MediaNodeKind::AudioEncode, audioTranscode ? outputCount : 0u, "audio encoder"},
        {MediaNodeKind::EncodedAudioCanonicalizer, audioTranscode ? outputCount : 0u,
         "encoded audio canonicalizer"}},
        "A/V common core shape");
    if (!cardinality) return cardinality;
    if (frameRateStage) {
        if (auto status = validateFrameRateInput(shape, binding); !status) return status;
    }
    if (auto group = validateGroupReferences(graph, binding);
        !group) {
        return group;
    }
    if (outputDomain) return ::media::Status::success();
    if (auto sourceMode = validateStartupSourceMode(shape, binding);
        !sourceMode) {
        return sourceMode;
    }
    return validateReleasedAudioBranch(shape, binding);
}

} // namespace media::ffmpeg::graph
