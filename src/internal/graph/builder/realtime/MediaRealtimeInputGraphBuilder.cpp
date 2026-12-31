#include "internal/graph/model/MediaRtpClockRoute.h"
#include "internal/graph/builder/realtime/MediaRealtimeInputGraphBuilder.h"
#include "internal/graph/model/MediaTranscodeStreamSetCodec.h"
#include "internal/graph/builder/MediaGraphBuildSupport.h"
#include "internal/graph/builder/realtime/MediaRealtimeOptionApplier.h"
#include "internal/graph/builder/segments/MediaPacketSelectSegmentBuilder.h"
#include "internal/graph/builder/segments/MediaRealtimeAvSyncInputSegmentBuilder.h"
#include <limits>
#include <string_view>
#include <tuple>

namespace media::ffmpeg::graph {
namespace {
constexpr const char* owner = "MediaRealtimeInputGraphBuilder";

struct RealtimePacketInputChain {
    MediaNodeId input;
    PacketSelectSegment packetSelect;
    std::vector<MediaNodeId> sourceMembers;
};

::media::Result<void> addRealtimeInputPorts(MediaGraph& graph, MediaNodeId input)
{
    return MediaGraphBuildSupport::addOutputPortChecked(graph,
                                                        owner,
                                                        input,
                                                        "format",
                                                        MediaStreamKind::Metadata,
                                                        MediaEdgeKind::Metadata,
                                                        MediaPayloadKind::FormatContext,
                                                        true,
                                                        true);
}

::media::Result<RealtimePacketInputChain> addRealtimePacketInputChain(
    MediaGraph& graph,
    MediaNodeKind inputKind,
    const std::string& prefix,
    const std::string& label,
    bool requiresProtocolClock,
    const std::optional<PacketSelectOutputPlan>& videoOutput,
    const std::optional<PacketSelectOutputPlan>& audioOutput,
    const MediaRealtimeRtpInputNodePlan& inputPlan,
    const MediaRealtimeEdgePolicySet& edgePolicies,
    const MediaEdgePolicy& genericPacketPolicy)
{
    if (!videoOutput && !audioOutput) {
        return ::media::Result<RealtimePacketInputChain>::failure(
            ::media::ErrorInfo::invalidArgument(
                "realtime input requires at least one planned packet output"));
    }
    for (const PacketSelectOutputPlan* output : {
             videoOutput ? &*videoOutput : nullptr,
             audioOutput ? &*audioOutput : nullptr}) {
        if (output &&
            (output->sourceStreamIndex < 0 ||
             (output->edgeKind != MediaEdgeKind::InputPacket &&
              output->edgeKind != MediaEdgeKind::EncodedPacket))) {
            return ::media::Result<RealtimePacketInputChain>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "realtime input requires complete packet output plans"));
        }
    }
    const MediaNodeId input = graph.addNode(inputKind, prefix, label);
    if (!input.isValid()) {
        return ::media::Result<RealtimePacketInputChain>::failure(
            ::media::ErrorInfo::internalError("MediaRealtimeRtpTranscodeGraphBuilder failed to add input node"));
    }
    if (auto status = MediaRealtimeOptionApplier::applyInputOptions(graph, input, inputPlan); !status) {
        return ::media::Result<RealtimePacketInputChain>::failure(status.error());
    }
    if (auto status = addRealtimeInputPorts(graph, input); !status) {
        return ::media::Result<RealtimePacketInputChain>::failure(status.error());
    }

    if (inputKind == MediaNodeKind::RawRtpInput) {
        if (requiresProtocolClock != (inputPlan.rtpPacketDelivery == MediaRtpPacketDelivery::ClockBinder))
            return ::media::Result<RealtimePacketInputChain>::failure(
                ::media::ErrorInfo::invalidArgument("RTP packet delivery conflicts with clock binding"));
        if (!inputPlan.rtpDepacketizer) {
            return ::media::Result<RealtimePacketInputChain>::failure(
                ::media::ErrorInfo::invalidArgument("raw RTP input requires depacketizer plan"));
        }
        if (auto status = MediaGraphBuildSupport::addOutputPortChecked(
                graph, owner, input, "clock", MediaStreamKind::Metadata, MediaEdgeKind::Event,
                MediaPayloadKind::GraphEvent, false, true); !status) {
            return ::media::Result<RealtimePacketInputChain>::failure(status.error());
        }
        if (auto status = MediaGraphBuildSupport::addOutputPortChecked(
                graph, owner, input, "event", MediaStreamKind::Metadata, MediaEdgeKind::Event,
                MediaPayloadKind::GraphEvent, false, true); !status) {
            return ::media::Result<RealtimePacketInputChain>::failure(status.error());
        }
        if (videoOutput.has_value() == audioOutput.has_value()) {
            return ::media::Result<RealtimePacketInputChain>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "raw RTP input requires exactly one planned packet output"));
        }
        const PacketSelectOutputPlan& output = videoOutput
            ? *videoOutput : *audioOutput;
        const MediaStreamKind stream = videoOutput
            ? MediaStreamKind::Video : MediaStreamKind::Audio;
        if (auto status = MediaGraphBuildSupport::addOutputPortWithFormatDescriptorChecked(
                graph, owner, input, "packet", stream, output.edgeKind,
                MediaPayloadKind::Packet, true, true,
                MediaGraphBuildSupport::streamIndexDescriptor(
                    stream, output.sourceStreamIndex)); !status) {
            return ::media::Result<RealtimePacketInputChain>::failure(
                status.error());
        }
        RealtimePacketInputChain chain;
        chain.input = input;
        chain.packetSelect.split = input;
        chain.sourceMembers = {input};
        return ::media::Result<RealtimePacketInputChain>::success(chain);
    }

    if (inputPlan.mpegTs) {
        const MediaNodeId demux = graph.addNode(MediaNodeKind::MpegTsDemux,
                                                prefix + ".mpegts_demux",
                                                "MPEG-TS program-clock demux");
        if (!demux.isValid()) {
            return ::media::Result<RealtimePacketInputChain>::failure(
                ::media::ErrorInfo::internalError("failed to add MPEG-TS demux node"));
        }
        if (auto status = MediaRealtimeOptionApplier::applyMpegTsDemuxOptions(
                graph, demux, *inputPlan.mpegTs); !status) {
            return ::media::Result<RealtimePacketInputChain>::failure(status.error());
        }
        if (auto status = MediaGraphBuildSupport::addInputPortChecked(
                graph, owner, demux, "format", MediaStreamKind::Metadata,
                MediaEdgeKind::Metadata, MediaPayloadKind::FormatContext, true, true); !status) {
            return ::media::Result<RealtimePacketInputChain>::failure(status.error());
        }
        for (const auto& [name, stream, output] : {
                 std::tuple{"video", MediaStreamKind::Video, videoOutput},
                 std::tuple{"audio", MediaStreamKind::Audio, audioOutput}}) {
            if (!output) continue;
            if (auto status = MediaGraphBuildSupport::addOutputPortWithFormatDescriptorChecked(
                    graph, owner, demux, name, stream, output->edgeKind,
                    MediaPayloadKind::Packet, false, true,
                    MediaGraphBuildSupport::streamIndexDescriptor(
                        stream, output->sourceStreamIndex)); !status) {
                return ::media::Result<RealtimePacketInputChain>::failure(
                    status.error());
            }
        }
        if (requiresProtocolClock) {
            if (auto status = MediaGraphBuildSupport::addOutputPortChecked(
                    graph, owner, demux, "clock", MediaStreamKind::Metadata,
                    MediaEdgeKind::Event, MediaPayloadKind::GraphEvent,
                    false, true); !status) {
                return ::media::Result<RealtimePacketInputChain>::failure(
                    status.error());
            }
        }
        if (auto status = MediaGraphBuildSupport::connectChecked(
                graph, owner, input, "format", demux, "format",
                "realtime.input.format -> mpegts_demux.format", edgePolicies.metadata); !status) {
            return ::media::Result<RealtimePacketInputChain>::failure(status.error());
        }
        RealtimePacketInputChain chain;
        chain.input = input;
        chain.packetSelect.demux = demux;
        chain.packetSelect.split = demux;
        chain.sourceMembers = {input, demux};
        return ::media::Result<RealtimePacketInputChain>::success(chain);
    }

    PacketSelectSegmentOptions packetSelectOptions;
    packetSelectOptions.prefix = prefix;
    packetSelectOptions.formatSourceNode = input;
    packetSelectOptions.formatSourcePort = "format";
    packetSelectOptions.metadataPolicy = edgePolicies.metadata;
    packetSelectOptions.packetPolicy = genericPacketPolicy;
    packetSelectOptions.selectedDemuxVideoStream = inputPlan.selectedDemuxVideoStream;
    packetSelectOptions.videoOutput = videoOutput;
    packetSelectOptions.audioOutput = audioOutput;
    auto packetSelect = MediaPacketSelectSegmentBuilder::buildDemuxStreamSplit(graph, packetSelectOptions);
    if (!packetSelect) {
        return ::media::Result<RealtimePacketInputChain>::failure(packetSelect.error());
    }

    RealtimePacketInputChain chain;
    chain.input = input;
    chain.packetSelect = packetSelect.value();
    chain.sourceMembers = {input, chain.packetSelect.demux, chain.packetSelect.split};
    return ::media::Result<RealtimePacketInputChain>::success(chain);
}

PacketSelectOutputPlan packetOutputPlan(int sourceStreamIndex,
                                        MediaBranchMode branchMode,
                                        bool normalizePacketCopy,
                                        bool synchronized) noexcept
{
    const MediaEdgeKind edgeKind =
        synchronized || branchMode != MediaBranchMode::CopyPacket ||
            normalizePacketCopy
        ? MediaEdgeKind::InputPacket
        : MediaEdgeKind::EncodedPacket;
    return PacketSelectOutputPlan{sourceStreamIndex, edgeKind};
}

::media::Result<MediaNodeId> addRtpClockGroup(
    MediaGraph& graph,
    const std::string& prefix,
    MediaNodeId videoInput,
    std::optional<MediaNodeId> audioInput,
    const MediaAvSyncPlan& avSync,
    const MediaRealtimeEdgePolicySet& edgePolicies)
{
    const bool hasAudio = avSync.members == MediaTranscodeStreamSet::AudioVideo;
    if ((!hasAudio && avSync.members != MediaTranscodeStreamSet::VideoOnly) ||
        (!hasAudio && avSync.domainRole != MediaAvSyncDomainRole::SourceContribution) ||
        audioInput.has_value() != hasAudio ||
        !avSync.rtpInput || !avSync.rtpInput->input.clockLossPolicy ||
        !avSync.rtpInput->videoInput.clockRate ||
        avSync.rtpInput->audioInput.clockRate.has_value() != hasAudio ||
        !avSync.rtpInput->input.senderReportTimeoutNs ||
        !avSync.rtpInput->input.maximumExtrapolationNs ||
        !avSync.rtpInput->input.maximumInterStreamClockOffsetSkewNs ||
        !avSync.rtpInput->input.maximumSenderClockRateErrorPpm ||
        !avSync.rtpInput->input.maximumSenderClockResidualNs ||
        !avSync.rtpInput->input.identityEvidenceTimeoutNs ||
        !mediaRtpCommonEpochPolicyOptionValue(
            avSync.rtpInput->input.commonEpochPolicy) ||
        avSync.rtpInput->input.streamAssociationMode !=
            (hasAudio ? MediaAvSyncRtpStreamAssociationMode::PlannedStreamPair
                      : MediaAvSyncRtpStreamAssociationMode::PlannedSingleStream)) {
        return ::media::Result<MediaNodeId>::failure(
            ::media::ErrorInfo::invalidArgument("RTP clock group requires a complete planner-owned A/V sync plan"));
    }
    const std::int64_t identityEvidenceTimeoutNs =
        avSync.rtpInput->input.identityEvidenceTimeoutNs->nanoseconds();
    const MediaNodeId group = graph.addNode(MediaRtpClockRouteShape::nodeKind(MediaRtpClockRouteRole::Group),
                                            prefix + ".rtp.clock_group",
                                            "Realtime RTP source clock group");
    if (!group.isValid()) {
        return ::media::Result<MediaNodeId>::failure(
            ::media::ErrorInfo::internalError("failed to add RTP clock group node"));
    }
    const auto set = [&](const char* key, std::string value) {
        return MediaGraphBuildSupport::setNodeOptionChecked(graph, owner, group, key, value);
    };
    auto encodedMembers = MediaTranscodeStreamSetCodec::encode(*avSync.members);
    if (!encodedMembers) return ::media::Result<MediaNodeId>::failure(encodedMembers.error());
    if (auto status = set("rtp_clock_group.members", std::string(encodedMembers.value())); !status)
        return ::media::Result<MediaNodeId>::failure(status.error());
    if (auto status = set("rtp_clock_group.invalidate_on_degraded",
            *avSync.rtpInput->input.clockLossPolicy == MediaRtpClockLossPolicy::InvalidateAndWait
                ? "true" : "false"); !status)
        return ::media::Result<MediaNodeId>::failure(status.error());
    if (auto status = set("rtp_clock_group.video_clock_rate", std::to_string(*avSync.rtpInput->videoInput.clockRate)); !status) return ::media::Result<MediaNodeId>::failure(status.error());
    if (hasAudio) {
        if (auto status = set("rtp_clock_group.audio_clock_rate", std::to_string(*avSync.rtpInput->audioInput.clockRate)); !status) return ::media::Result<MediaNodeId>::failure(status.error());
    }
    if (auto status = set("rtp_clock_group.sender_report_timeout_ns", std::to_string(avSync.rtpInput->input.senderReportTimeoutNs->nanoseconds())); !status) return ::media::Result<MediaNodeId>::failure(status.error());
    if (auto status = set("rtp_clock_group.maximum_extrapolation_ns", std::to_string(avSync.rtpInput->input.maximumExtrapolationNs->nanoseconds())); !status) return ::media::Result<MediaNodeId>::failure(status.error());
    if (hasAudio) {
        if (auto status = set(
                "rtp_clock_group.maximum_inter_stream_clock_offset_skew_ns",
                std::to_string(avSync.rtpInput->input
                                   .maximumInterStreamClockOffsetSkewNs
                                   ->nanoseconds()));
            !status) {
            return ::media::Result<MediaNodeId>::failure(status.error());
        }
    }
    if (auto status = set("rtp_clock_group.maximum_sender_clock_residual_ns", std::to_string(avSync.rtpInput->input.maximumSenderClockResidualNs->nanoseconds())); !status) return ::media::Result<MediaNodeId>::failure(status.error());
    if (auto status = set("rtp_clock_group.video_cname_timeout_ns", std::to_string(identityEvidenceTimeoutNs)); !status) return ::media::Result<MediaNodeId>::failure(status.error());
    if (hasAudio) {
        if (auto status = set("rtp_clock_group.audio_cname_timeout_ns", std::to_string(identityEvidenceTimeoutNs)); !status) return ::media::Result<MediaNodeId>::failure(status.error());
    }
    if (auto status = set("rtp_clock_group.require_matching_cname",
                          "false"); !status) {
        return ::media::Result<MediaNodeId>::failure(status.error());
    }
    if (auto status = set("rtp_clock_group.maximum_sender_clock_rate_error_ppm", std::to_string(*avSync.rtpInput->input.maximumSenderClockRateErrorPpm)); !status) return ::media::Result<MediaNodeId>::failure(status.error());
    if (auto status = set(
            "rtp_clock_group.common_epoch_policy",
            mediaRtpCommonEpochPolicyOptionValue(
                avSync.rtpInput->input.commonEpochPolicy)); !status) {
        return ::media::Result<MediaNodeId>::failure(status.error());
    }
    const struct PortSpec {
        const char* name;
    } inputs[] = {{"video_clock"}, {"video_event"}, {"audio_clock"}, {"audio_event"}};
    for (const auto& input : inputs) {
        if (!hasAudio && std::string_view(input.name).starts_with("audio_")) continue;
        if (auto status = MediaGraphBuildSupport::addInputPortChecked(
                graph, owner, group, input.name, MediaStreamKind::Metadata,
                MediaEdgeKind::Event, MediaPayloadKind::GraphEvent, true, false); !status) {
            return ::media::Result<MediaNodeId>::failure(status.error());
        }
    }
    if (auto status = MediaGraphBuildSupport::addOutputPortChecked(
            graph, owner, group, "clock_group", MediaStreamKind::Metadata,
            MediaEdgeKind::Event, MediaPayloadKind::GraphEvent, false, true); !status) {
        return ::media::Result<MediaNodeId>::failure(status.error());
    }
    return ::media::Result<MediaNodeId>::success(group);
}

} // namespace

static ::media::Result<MediaRealtimeInputGraph> appendInput(
    MediaGraph& graph, const std::string& prefix, RealtimeInputType inputType,
    const MediaRealtimeRtpInputNodePlan& inputPlan, int videoStreamIndex,
    MediaBranchMode videoMode, const MediaVideoPacketInputPolicies* videoRuntime,
    const MediaRealtimeAvSourceRuntimePlan* avRuntime,
    const MediaVideoSourcePlan* sourceVideo, std::optional<std::uint64_t> sourceRegistryCapacity)
{
    if (prefix.empty()) return ::media::Result<MediaRealtimeInputGraph>::failure(
        ::media::ErrorInfo::invalidArgument("Realtime input requires a graph prefix"));
    const MediaNodeKind inputKind = inputType == RealtimeInputType::RtpPort
        ? MediaRtpClockRouteShape::nodeKind(MediaRtpClockRouteRole::VideoInput)
        : MediaNodeKind::RealtimeInput;
    if ((videoRuntime == nullptr) == (avRuntime == nullptr)) {
        return ::media::Result<MediaRealtimeInputGraph>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Realtime graph requires exactly one typed runtime product"));
    }
    const MediaRealtimeEdgePolicySet& edgePolicies = videoRuntime
        ? videoRuntime->edges
        : avRuntime->edgePolicies;
    std::optional<MediaAvRuntimeRegistrationPlan> registration;
    if (avRuntime) registration.emplace();
    const bool synchronized = avRuntime != nullptr;
    if (inputPlan.rtpPacketDelivery == MediaRtpPacketDelivery::ReceiverTimedDecoderDrain &&
        (videoMode != MediaBranchMode::TranscodeFrame || inputPlan.requiresPreparedInput != true))
        return ::media::Result<MediaRealtimeInputGraph>::failure(::media::ErrorInfo::invalidArgument(
            "RTP decoder drain requires a prepared video decode branch"));
    const bool audioBranchEnabled = avRuntime && avRuntime->synchronization.members == MediaTranscodeStreamSet::AudioVideo;
    if (avRuntime && avRuntime->audioPipeline.enabled != audioBranchEnabled)
        return ::media::Result<MediaRealtimeInputGraph>::failure(::media::ErrorInfo::invalidArgument(
            "Input graph members differ from the audio pipeline"));
    const MediaRealtimeRtpInputNodePlan* isolatedAudioInput =
        avRuntime && avRuntime->isolatedAudioInput
        ? &*avRuntime->isolatedAudioInput
        : nullptr;
    const bool videoPacketNormalization = videoRuntime
        ? videoRuntime->normalizePacketCopy
        : false;
    const std::optional<PacketSelectOutputPlan> videoPacketOutput{
        packetOutputPlan(videoStreamIndex,
                         videoMode,
                         videoPacketNormalization,
                         synchronized)};
    const std::optional<PacketSelectOutputPlan> audioPacketOutput = audioBranchEnabled
        ? std::optional<PacketSelectOutputPlan>{packetOutputPlan(
              avRuntime->audioPipeline.sourceStreamIndex,
              avRuntime->audioPipeline.branchMode,
              false, synchronized)}
        : std::nullopt;
    const bool isolateRawRtpAudio = isolatedAudioInput != nullptr;
    const MediaEdgePolicy& videoIngressPacketPolicy = videoRuntime
        ? videoRuntime->ingressPacket
        : edgePolicies.synchronizedPacket;
    auto videoInputChain = addRealtimePacketInputChain(graph,
                                                       inputKind,
                                                       isolateRawRtpAudio ? prefix + ".video.input" : prefix + ".input",
                                                       "Realtime media input",
                                                       synchronized,
                                                       videoPacketOutput,
                                                       isolateRawRtpAudio
                                                           ? std::optional<PacketSelectOutputPlan>{}
                                                           : audioPacketOutput,
                                                       inputPlan,
                                                       edgePolicies,
                                                       videoIngressPacketPolicy);
    if (!videoInputChain) {
        return ::media::Result<MediaRealtimeInputGraph>::failure(videoInputChain.error());
    }

    if (registration) registration->processing.source = videoInputChain.value().sourceMembers;

    RealtimePacketInputChain audioInputChain;
    MediaNodeId protocolClockNode = MediaNodeId::invalid();
    if (isolateRawRtpAudio) {
        auto audioInput = addRealtimePacketInputChain(graph,
                                                      MediaRtpClockRouteShape::nodeKind(MediaRtpClockRouteRole::AudioInput),
                                                      prefix + ".audio.input",
                                                      "Realtime audio RTP input",
                                                      synchronized,
                                                      std::nullopt,
                                                      audioPacketOutput,
                                                      *isolatedAudioInput,
                                                      edgePolicies,
                                                      edgePolicies.synchronizedPacket);
        if (!audioInput) {
            return ::media::Result<MediaRealtimeInputGraph>::failure(audioInput.error());
        }
        audioInputChain = audioInput.value();
        if (registration) registration->processing.source.insert(
            registration->processing.source.end(), audioInputChain.sourceMembers.begin(),
            audioInputChain.sourceMembers.end());

    }
    if (avRuntime && avRuntime->synchronization.sourceClockMode == MediaAvSyncSourceClockMode::RtpSenderReports) {
        if (!inputPlan.rtpTransport || audioBranchEnabled != isolateRawRtpAudio ||
            (isolatedAudioInput && !isolatedAudioInput->rtpTransport))
            return ::media::Result<MediaRealtimeInputGraph>::failure(::media::ErrorInfo::invalidArgument(
                "RTP input graph requires matching planned stream transports"));
        auto clockGroup = addRtpClockGroup(graph, prefix, videoInputChain.value().input,
            isolateRawRtpAudio ? std::optional<MediaNodeId>(audioInputChain.input) : std::nullopt,
            avRuntime->synchronization, edgePolicies);
        if (!clockGroup) return ::media::Result<MediaRealtimeInputGraph>::failure(clockGroup.error());
        protocolClockNode = clockGroup.value();
        registration->processing.source.push_back(clockGroup.value());
    }

    MediaNodeId videoPacketSourceNode = videoInputChain.value().packetSelect.split;
    std::string videoPacketSourcePort = inputType == RealtimeInputType::RtpPort ? "packet" : "video";
    MediaNodeId audioPacketSourceNode = isolateRawRtpAudio
        ? audioInputChain.packetSelect.split
        : videoInputChain.value().packetSelect.split;
    std::string audioPacketSourcePort = isolateRawRtpAudio ? "packet" : "audio";
    std::optional<MediaRealtimeAvSyncInputEndpoints> synchronizedInput;
    if (avRuntime) {
        if (!avRuntime->synchronization.sourceClockMode) {
            return ::media::Result<MediaRealtimeInputGraph>::failure(
                ::media::ErrorInfo::notInitialized(
                    "Synchronized realtime input requires its planned source clock mode"));
        }
        switch (*avRuntime->synchronization.sourceClockMode) {
        case MediaAvSyncSourceClockMode::RtpSenderReports:
            if (!protocolClockNode.isValid()) {
                return ::media::Result<MediaRealtimeInputGraph>::failure(
                    ::media::ErrorInfo::notInitialized(
                        "Synchronized RTP input requires its planned RTP clock group"));
            }
            break;
        case MediaAvSyncSourceClockMode::MpegTsPcr:
            if (!videoInputChain.value().packetSelect.demux.isValid()) {
                return ::media::Result<MediaRealtimeInputGraph>::failure(
                    ::media::ErrorInfo::notInitialized(
                        "Synchronized MPEG-TS input requires a selected-program demux clock"));
            }
            protocolClockNode = videoInputChain.value().packetSelect.demux;
            break;
        case MediaAvSyncSourceClockMode::DemuxTimestamps:
            if (protocolClockNode.isValid()) {
                return ::media::Result<MediaRealtimeInputGraph>::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "Demux timestamp input rejects an external protocol clock"));
            }
            break;
        default:
            return ::media::Result<MediaRealtimeInputGraph>::failure(
                ::media::ErrorInfo::unsupported(
                    "Synchronized realtime input source clock mode is unsupported"));
        }
        MediaRealtimeAvSyncInputSegmentOptions syncOptions;
        syncOptions.prefix = prefix + ".av_sync";
        syncOptions.sources.video =
            MediaEndpoint{videoPacketSourceNode, videoPacketSourcePort};
        syncOptions.sources.audio =
            audioBranchEnabled ? MediaEndpoint{audioPacketSourceNode, audioPacketSourcePort} : MediaEndpoint{};
        syncOptions.sources.protocolClock = protocolClockNode.isValid()
            ? MediaEndpoint{
                  protocolClockNode,
                  *avRuntime->synchronization.sourceClockMode == MediaAvSyncSourceClockMode::RtpSenderReports
                      ? "clock_group" : "clock"}
            : MediaEndpoint{};
        const bool decoded = std::holds_alternative<MediaDecodedVideoAssemblyTiming>(avRuntime->assembly.video.timing);
        if (decoded) {
            if (!sourceVideo || !sourceRegistryCapacity || !*sourceRegistryCapacity)
                return ::media::Result<MediaRealtimeInputGraph>::failure(
                    ::media::ErrorInfo::notInitialized("Decoded startup requires its source video and registry capacity plans"));
            MediaVideoSourceBranchOptions decoder;
            decoder.prefix = prefix + ".video";
            decoder.plan = *sourceVideo;
            decoder.sourceStreamIndex = videoStreamIndex;
            decoder.timing = MediaSourcePresentationTiming{};
            decoder.queues = avRuntime->queues;
            decoder.edgePolicies = avRuntime->edgePolicies;
            decoder.canonicalLineageCapacity = *sourceRegistryCapacity;
            decoder.generationStartRequiresKeyFrame = avRuntime->synchronization.startup.requireVideoKeyFrame;
            decoder.formatSourceNode = videoInputChain.value().input;
            decoder.formatSourcePort = "format";
            syncOptions.decodedVideo = std::move(decoder);
        }
        syncOptions.releasedVideoStreamIndex = videoStreamIndex;
        if (audioBranchEnabled) syncOptions.releasedAudioStreamIndex =
            avRuntime->audioPipeline.sourceStreamIndex;
        syncOptions.releasedVideoEdgeKind = decoded ? MediaEdgeKind::RawFrame :
            videoMode == MediaBranchMode::CopyPacket
                ? MediaEdgeKind::EncodedPacket
                : MediaEdgeKind::InputPacket;
        if (audioBranchEnabled) syncOptions.releasedAudioEdgeKind =
            avRuntime->audioPipeline.branchMode == MediaBranchMode::CopyPacket
                ? MediaEdgeKind::EncodedPacket
                : MediaEdgeKind::InputPacket;
        auto assembled = MediaRealtimeAvSyncInputSegmentBuilder::build(
            graph, syncOptions, *avRuntime);
        if (!assembled) {
            return ::media::Result<MediaRealtimeInputGraph>::failure(assembled.error());
        }
        synchronizedInput = std::move(assembled).value();
        registration->input = synchronizedInput->registration;
        registration->processing.source.insert(registration->processing.source.end(),
            synchronizedInput->sourceMembers.begin(), synchronizedInput->sourceMembers.end());
        videoPacketSourceNode = synchronizedInput->releasedVideo.node;
        videoPacketSourcePort = synchronizedInput->releasedVideo.port;
        audioPacketSourceNode = synchronizedInput->releasedAudio.node;
        audioPacketSourcePort = synchronizedInput->releasedAudio.port;
    }

    MediaRealtimeInputGraph result;
    result.videoFormat = {videoInputChain.value().input, "format"};
    if (audioBranchEnabled) result.audioFormat = {isolateRawRtpAudio ? audioInputChain.input : videoInputChain.value().input, "format"};
    if (avRuntime && std::holds_alternative<MediaDecodedVideoAssemblyTiming>(avRuntime->assembly.video.timing))
        result.videoFrame = {videoPacketSourceNode, videoPacketSourcePort};
    else {
        result.videoPacket = {videoPacketSourceNode, videoPacketSourcePort};
        const auto& selection = videoInputChain.value().packetSelect;
        result.videoPacketProducer = inputType == RealtimeInputType::RtpPort ? selection.split : selection.demux;
    }
    if (audioBranchEnabled) result.audioPacket = {audioPacketSourceNode, audioPacketSourcePort};
    result.synchronized = std::move(synchronizedInput);
    if (registration) result.sourceMembers = std::move(registration->processing.source);
    else result.sourceMembers = std::move(videoInputChain.value().sourceMembers);
    return ::media::Result<MediaRealtimeInputGraph>::success(std::move(result));
}

Result<MediaRealtimeInputGraph> MediaRealtimeInputGraphBuilder::appendVideoPackets(
    MediaGraph& graph, const std::string& prefix, RealtimeInputType type,
    const MediaRealtimeRtpInputNodePlan& input, int streamIndex, MediaBranchMode mode,
    const MediaVideoPacketInputPolicies& policies)
{
    if (type == RealtimeInputType::Hdmi)
        return Result<MediaRealtimeInputGraph>::failure(ErrorInfo::invalidArgument("Capture supplies frames, not packets"));
    return appendInput(graph, prefix, type, input, streamIndex, mode, &policies, nullptr, nullptr, std::nullopt);
}

::media::Result<MediaRealtimeInputGraph> MediaRealtimeInputGraphBuilder::appendCapture(
    MediaGraph& graph, const std::string& prefix, const MediaCaptureInputPlan& capture)
{
    using Input = ::media::Result<MediaRealtimeInputGraph>;
    if (!capture.videoBufferCount || capture.videoBufferCount > std::numeric_limits<int>::max())
        return Input::failure(::media::ErrorInfo::invalidArgument("invalid capture video buffer count"));
    const auto source = graph.addNode(MediaNodeKind::CaptureInput, prefix + ".capture", "Capture input");
    if (!source.isValid()) return Input::failure(::media::ErrorInfo::internalError("cannot add capture input node"));
    auto count = MediaGraphBuildSupport::setNodeOptionChecked(graph, owner, source,
        "capture.buffer_count", std::to_string(capture.videoBufferCount));
    if (!count) return Input::failure(count.error());
    auto ownership = MediaGraphBuildSupport::setNodeOptionChecked(graph, owner, source,
        "capture.copy_video_to_graph", capture.copyVideoToGraph ? "1" : "0");
    if (!ownership) return Input::failure(ownership.error());
    auto port = MediaGraphBuildSupport::addOutputPortChecked(graph, owner, source, "video",
        MediaStreamKind::Video, MediaEdgeKind::RawFrame, MediaPayloadKind::Frame, true, true);
    if (!port) return Input::failure(port.error());
    MediaRealtimeInputGraph input;
    auto format = addRealtimeInputPorts(graph, source);
    if (!format) return Input::failure(format.error());
    auto codec = MediaGraphBuildSupport::addOutputPortChecked(graph, owner, source, "source_codec",
        MediaStreamKind::Video, MediaEdgeKind::Metadata, MediaPayloadKind::CodecContext, false, false);
    if (!codec) return Input::failure(codec.error());
    if (capture.audioBlockSamples) {
        auto limit = MediaGraphBuildSupport::setNodeOptionChecked(graph, owner, source,
            "capture.audio_block_samples", std::to_string(*capture.audioBlockSamples));
        if (!limit) return Input::failure(limit.error());
        auto audio = MediaGraphBuildSupport::addOutputPortChecked(graph, owner, source, "audio",
            MediaStreamKind::Audio, MediaEdgeKind::RawFrame, MediaPayloadKind::Frame, true, true);
        if (!audio) return Input::failure(audio.error());
        input.audioFrame = {source, "audio"};
        input.audioFormat = {source, "format"};
    }
    input.videoFrame = {source, "video"};
    input.videoFormat = {source, "format"};
    input.videoSourceCodec = {source, "source_codec"};
    input.sourceMembers.push_back(source);
    return Input::success(std::move(input));
}

::media::Result<MediaRealtimeInputGraph> MediaRealtimeInputGraphBuilder::append(
    MediaGraph& graph, const std::string& prefix, const MediaRealtimeRtpTranscodePlan& plan)
{
    if (plan.inputType == RealtimeInputType::Hdmi) {
        using Input = ::media::Result<MediaRealtimeInputGraph>;
        if (plan.requiredPreparedInputKind != MediaPreparedRealtimeInputKind::Capture || !plan.capture)
            return Input::failure(::media::ErrorInfo::invalidArgument("HDMI graph requires a prepared capture"));
        auto built = appendCapture(graph, prefix, *plan.capture);
        if (!built) return built;
        auto input = std::move(built).value();
        const auto source = input.videoFrame.node;
        if (const auto* sync = std::get_if<MediaRealtimeAvSyncRuntimePlan>(&plan.runtime)) {
            auto generation = MediaGraphBuildSupport::setNodeOptionChecked(graph, owner, source,
                "capture.initial_generation", std::to_string(sync->assembly.initialGeneration));
            if (!generation) return Input::failure(generation.error());
            auto clock = MediaGraphBuildSupport::addOutputPortChecked(graph, owner, source, "clock",
                MediaStreamKind::Metadata, MediaEdgeKind::Event, MediaPayloadKind::GraphEvent, true, true);
            if (!clock) return Input::failure(clock.error());
            MediaRealtimeAvSyncInputSegmentOptions options;
            options.prefix = prefix + ".av_sync";
            options.sources = {input.videoFrame, input.audioFrame, {source, "clock"}};
            options.releasedVideoStreamIndex = plan.videoPlan.sourceStreamIndex;
            options.releasedAudioStreamIndex = sync->audioPipeline.sourceStreamIndex;
            options.releasedVideoEdgeKind = MediaEdgeKind::RawFrame;
            options.releasedAudioEdgeKind = MediaEdgeKind::RawFrame;
            auto assembled = MediaRealtimeAvSyncInputSegmentBuilder::build(graph, options, *sync);
            if (!assembled) return Input::failure(assembled.error());
            input.synchronized = std::move(assembled).value();
            input.videoFrame = input.synchronized->releasedVideo;
            input.audioFrame = input.synchronized->releasedAudio;
            input.sourceMembers = input.synchronized->sourceMembers;
            input.sourceMembers.push_back(source);
        }
        return Input::success(std::move(input));
    }
    if (const auto* video = std::get_if<MediaRealtimeVideoRuntimePlan>(&plan.runtime)) {
        return appendVideoPackets(graph, prefix, plan.inputType, plan.input, plan.videoPlan.sourceStreamIndex,
            plan.videoPlan.branchMode, {video->edgePolicies, video->lineageEdgePolicies.ingressPacket,
                video->packetCopyNormalizationRequired});
    }
    return appendInput(graph, prefix, plan.inputType, plan.input, plan.videoPlan.sourceStreamIndex,
        plan.videoPlan.branchMode, nullptr,
        std::get_if<MediaRealtimeAvSyncRuntimePlan>(&plan.runtime), nullptr, std::nullopt);
}

::media::Result<MediaRealtimeInputGraph> MediaRealtimeInputGraphBuilder::append(
    MediaGraph& graph, const std::string& prefix, const MediaRealtimeCompositionSourcePlan& plan)
{
    return appendInput(graph, prefix, plan.inputType, plan.input, plan.videoStreamIndex,
        MediaBranchMode::TranscodeFrame, nullptr, &plan.runtime, &plan.video, plan.lineageRegistryCapacity);
}

} // namespace media::ffmpeg::graph
