#include "internal/graph/runtime/validation/MediaRealtimeVideoGraphShapeValidator.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpTranscodePlanner.h"

#include "internal/graph/core/MediaGraph.h"
#include "internal/graph/model/MediaMuxSessionKind.h"
#include "internal/graph/model/MediaOutputResourceKind.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/model/MediaTranscodeStreamSetCodec.h"
#include "internal/graph/nodes/MediaRequiredNodeOptions.h"
#include "internal/graph/nodes/video/MediaVideoFilterExecutionPlanCodec.h"
#include "internal/graph/nodes/output/MediaProjectMpegTsPlanSourceNodePlanCodec.h"
#include "internal/graph/nodes/output/MediaRtpDatagramMaterializerNodePlanCodec.h"
#include "internal/graph/runtime/factory/MediaRealtimeRuntimeBinding.h"
#include "internal/graph/runtime/validation/MediaAvSyncGraphShape.h"
#include "internal/graph/runtime/validation/MediaDatagramOutputGraphShapeValidator.h"
#include "internal/graph/runtime/validation/MediaGraphShapeQuery.h"

#include <initializer_list>
#include <algorithm>
#include <string>
#include <string_view>
#include <variant>

namespace media::ffmpeg::graph {
namespace {

bool audioOrAvNode(MediaNodeKind kind) noexcept
{
    switch (kind) {
    case MediaNodeKind::AudioCodecResolver:
    case MediaNodeKind::AudioDecode:
    case MediaNodeKind::AudioStartupTrim:
    case MediaNodeKind::AudioResample:
    case MediaNodeKind::AudioEncode:
    case MediaNodeKind::RtpControlOutput:
    case MediaNodeKind::RtpClockGroup:
    case MediaNodeKind::RtpPacketClockBinder:
    case MediaNodeKind::DemuxPacketClockBinder:
    case MediaNodeKind::RtpClockSnapshotFanout:
    case MediaNodeKind::AvStartupCoordinator:
    case MediaNodeKind::AvOutputScheduler:
    case MediaNodeKind::PlaybackEpochBinder:
    case MediaNodeKind::CanonicalInput:
    case MediaNodeKind::LockedPacketGate:
    case MediaNodeKind::AvBoundReleaseExtractor:
    case MediaNodeKind::ActivatedStartupReleaseSequencer:
    case MediaNodeKind::RtpSourceClockStateAdapter:
    case MediaNodeKind::AvStartupClock:
    case MediaNodeKind::SourceClockStateFanout:
    case MediaNodeKind::AudioDriftController:
    case MediaNodeKind::EncodedAudioCanonicalizer:
    case MediaNodeKind::ScheduledOutputRouter:
        return true;
    default:
        return false;
    }
}

bool legacyOutputNode(MediaNodeKind kind) noexcept
{
    switch (kind) {
    case MediaNodeKind::RtpMux:
    case MediaNodeKind::RtpOutput:
    case MediaNodeKind::SdpWriter:
        return true;
    default:
        return false;
    }
}

const MediaEdge* exactCodecEdge(
    const MediaGraph& graph,
    const MediaPort& input,
    MediaNodeKind sourceKind,
    MediaStreamKind stream,
    const MediaEdgePolicy& policy) noexcept
{
    const MediaEdge* match = nullptr;
    for (const MediaEdge& edge : graph.edges()) {
        if (edge.to.portId != input.id) continue;
        if (match) return nullptr;
        match = &edge;
    }
    if (!match || match->policy != policy) return nullptr;
    const MediaNode* source = graph.findNode(match->from.nodeId);
    const MediaPort* port = graph.findPort(match->from.portId);
    return source && source->kind == sourceKind && port &&
            port->nodeId == source->id && port->name == "codec_parameters" &&
            MediaGraphShapeQuery::validPort(port, MediaPortDirection::Output, stream,
                      MediaEdgeKind::Metadata,
                      MediaPayloadKind::CodecParameters)
        ? match
        : nullptr;
}

::media::Status invalid(const char* field)
{
    return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
        std::string("Invalid VideoOnly runtime graph shape: ") + field));
}

::media::Status validateRawRtpInput(
    const MediaGraph& graph,
    const std::optional<MediaRealtimeRtpTransportPlan>& transport)
{
    const MediaAvSyncGraphShape shape(graph);
    const auto inputs = shape.nodes(MediaNodeKind::RawRtpInput);
    if (!transport) {
        return inputs.empty()
            ? ::media::Status::success()
            : invalid("raw RTP input without transport product");
    }
    if (inputs.size() != 1) {
        return invalid("raw RTP input cardinality");
    }
    const MediaNodeOptions& options = inputs.front()->options;
    if (!shape.nodes(MediaNodeKind::VideoOutputFanout).empty() &&
        options.value("source.playback_epoch.identity_transition") != "replan_session") {
        return invalid("shared RTP playback source lacks identity transition authority");
    }
    auto senderReportTimeout = requiredPositiveIntNodeOption(
        &options, "RawRtpInputNode", "rtcp.sender_report_timeout_ms");
    auto maximumExtrapolation = requiredPositiveInt64NodeOption(
        &options, "RawRtpInputNode", "rtcp.maximum_extrapolation_ns");
    auto cnameTimeout = requiredPositiveIntNodeOption(
        &options, "RawRtpInputNode", "rtcp.cname_timeout_ms");
    auto requireSenderReports = requiredBoolNodeOption(
        &options, "RawRtpInputNode", "rtcp.require_sender_reports");
    auto requireCname = requiredBoolNodeOption(
        &options, "RawRtpInputNode", "rtcp.require_cname");
    if (!senderReportTimeout || !maximumExtrapolation || !cnameTimeout ||
        !requireSenderReports || !requireCname ||
        senderReportTimeout.value() != transport->senderReportTimeoutMs ||
        maximumExtrapolation.value() !=
            static_cast<std::int64_t>(transport->maximumExtrapolationMs) *
                1'000'000 ||
        cnameTimeout.value() != transport->cnameTimeoutMs ||
        requireSenderReports.value() != transport->requireSenderReports ||
        requireCname.value() != transport->requireCname) {
        return invalid("raw RTP clock liveness options differ from transport product");
    }
    return ::media::Status::success();
}

const MediaEdge* exactEdge(
    const MediaGraph& graph,
    const MediaNode& source,
    const char* sourcePort,
    const MediaNode& target,
    const char* targetPort,
    const MediaEdgePolicy& policy) noexcept
{
    const MediaPort* from = source.findOutputPort(sourcePort);
    const MediaPort* to = target.findInputPort(targetPort);
    if (!from || !to) return nullptr;
    const MediaEdge* edge = MediaGraphShapeQuery::singleEdge(graph, from->id, to->id);
    return edge && edge->policy == policy ? edge : nullptr;
}

::media::Status validateLineageEdges(
    const MediaGraph& graph,
    const MediaRealtimeVideoRuntimePlan& runtime,
    const MediaVideoLineageEdgePolicySet& sharedInput)
{
    const MediaAvSyncGraphShape shape(graph);
    const auto demux = shape.nodes(MediaNodeKind::Demux);
    const auto split = shape.nodes(MediaNodeKind::StreamSplit);
    if (demux.size() != split.size() || demux.size() > 1) {
        return invalid("generic ingress cardinality");
    }
    if (!demux.empty() &&
        !exactEdge(graph, *demux.front(), "packet", *split.front(),
                   "packet", sharedInput.ingressPacket)) {
        return invalid("generic ingress packet policy");
    }

    const auto decode = shape.nodes(MediaNodeKind::VideoDecode);
    if (decode.empty()) {
        const auto normalize = shape.nodes(MediaNodeKind::PacketNormalize);
        if (normalize.size() > 1) {
            return invalid("packet-copy normalization cardinality");
        }
        if (!normalize.empty()) {
            const MediaPort* packetInput =
                normalize.front()->findInputPort("packet");
            if (!packetInput ||
                MediaGraphShapeQuery::incomingEdgeCount(graph, packetInput->id) != 1) {
                return invalid("packet-copy startup source cardinality");
            }
            const MediaEdge* packetEdge = nullptr;
            for (const MediaEdge& edge : graph.edges()) {
                if (edge.to.portId == packetInput->id) packetEdge = &edge;
            }
            const MediaNode* source = packetEdge
                ? graph.findNode(packetEdge->from.nodeId)
                : nullptr;
            const MediaPort* sourcePort = packetEdge
                ? graph.findPort(packetEdge->from.portId)
                : nullptr;
            if (!source || !sourcePort ||
                ((source->kind != MediaNodeKind::StreamSplit ||
                  sourcePort->name != "video") &&
                 (source->kind != MediaNodeKind::MpegTsDemux ||
                  sourcePort->name != "video") &&
                 (source->kind != MediaNodeKind::RawRtpInput ||
                  sourcePort->name != "packet")) ||
                packetEdge->policy !=
                    runtime.lineageEdgePolicies.startupPacket) {
                return invalid(
                    "packet-copy startup edge source or policy");
            }
        }
        return ::media::Status::success();
    }
    const auto transfer = shape.nodes(MediaNodeKind::HardwareTransfer);
    const auto timestamp = shape.nodes(MediaNodeKind::VideoTimestamp);
    const auto frameRate = shape.nodes(MediaNodeKind::VideoFrameRate);
    std::vector<const MediaNode*> filter;
    const MediaNode* sourceCopy = nullptr;
    for (const auto* node : shape.nodes(MediaNodeKind::VideoFilter)) {
        auto execution = MediaVideoFilterExecutionPlanCodec::decode(node->options);
        if (!execution) return invalid("video filter lacks a valid execution contract");
        if (execution.value().timing == MediaVideoFilterTimingAuthority::SourceFrame) {
            if (sourceCopy || node->inputPorts.size() != 1 || node->outputPorts.size() != 1)
                return invalid("shared source copy cardinality or metadata dependency");
            sourceCopy = node;
        } else filter.push_back(node);
    }
    const auto encode = shape.nodes(MediaNodeKind::VideoEncode);
    const auto gate = shape.nodes(MediaNodeKind::PacketStartGate);
    if (decode.size() != 1 || transfer.size() != 1 ||
        timestamp.size() != 1 || frameRate.size() != 1 ||
        encode.size() != 1 || gate.size() > 1) {
        return invalid("video lineage node cardinality");
    }
    auto filterActive = requiredBoolNodeOption(
        &encode.front()->options, "VideoEncodeNode", "pipeline.filter_active");
    if (!filterActive ||
        filter.size() != (filterActive.value() ? 1U : 0U)) {
        return invalid("video filter cardinality differs from planner product");
    }

    const MediaNode& packetTarget = gate.empty()
        ? *decode.front()
        : *gate.front();
    const MediaPort* packetInput = packetTarget.findInputPort("packet");
    if (!packetInput || MediaGraphShapeQuery::incomingEdgeCount(graph, packetInput->id) != 1) {
        return invalid("startup packet source cardinality");
    }
    const MediaEdge* startup = nullptr;
    for (const MediaEdge& edge : graph.edges()) {
        if (edge.to.portId == packetInput->id) startup = &edge;
    }
    const MediaNode* startupSource = startup
        ? graph.findNode(startup->from.nodeId)
        : nullptr;
    const MediaPort* startupPort = startup
        ? graph.findPort(startup->from.portId)
        : nullptr;
    const bool validSource = startupSource && startupPort &&
        ((startupSource->kind == MediaNodeKind::StreamSplit &&
          startupPort->name == "video") ||
         (startupSource->kind == MediaNodeKind::MpegTsDemux &&
          startupPort->name == "video") ||
         (startupSource->kind == MediaNodeKind::RawRtpInput &&
          startupPort->name == "packet"));
    if (!validSource ||
        startup->policy != sharedInput.startupPacket) {
        return invalid("startup packet edge source or policy");
    }
    if (!gate.empty() &&
        !exactEdge(graph, *gate.front(), "packet", *decode.front(),
                   "packet", sharedInput.startupPacket)) {
        return invalid("post-gate startup packet policy");
    }

    const bool validPreparedFrameEdge = filterActive.value()
        ? exactEdge(graph, *frameRate.front(), "frame", *filter.front(),
                    "frame", runtime.lineageEdgePolicies.frame) != nullptr &&
              exactEdge(graph, *filter.front(), "frame", *encode.front(),
                        "frame", runtime.lineageEdgePolicies.preparedFrame) != nullptr
        : exactEdge(graph, *frameRate.front(), "frame", *encode.front(),
                    "frame", runtime.lineageEdgePolicies.preparedFrame) != nullptr;
    const auto fanout = shape.nodes(MediaNodeKind::VideoOutputFanout);
    if (fanout.size() > 1) return invalid("video output distributor cardinality");
    const MediaNode* frameSource = decode.front();
    if (sourceCopy) {
        const auto displays = shape.nodes(MediaNodeKind::VideoPresentation);
        if (fanout.empty() && displays.empty())
            return invalid("shared source copy requires a distributor or presentation consumer");
        for (const auto* display : displays) {
            const auto* input = display->findInputPort("frame");
            const auto* edge = input ? MediaGraphShapeQuery::singleIncomingEdge(graph, input->id) : nullptr;
            const auto* output = sourceCopy->findOutputPort("frame");
            if (!edge || !output || edge->from.nodeId != sourceCopy->id || edge->from.portId != output->id)
                return invalid("presentation must consume the shared source frame");
        }
        if (!exactEdge(graph, *frameSource, "frame", *sourceCopy, "frame", sharedInput.frame))
            return invalid("shared source copy differs from its decoder frame contract");
        frameSource = sourceCopy;
    }
    if (!fanout.empty()) {
        const auto& distributor = *fanout.front();
        if (distributor.inputPorts.size() != 1 || distributor.outputPorts.size() != 1 ||
            !MediaGraphShapeQuery::validPort(distributor.findInputPort("frame"),
                MediaPortDirection::Input, MediaStreamKind::Video,
                MediaEdgeKind::RawFrame, MediaPayloadKind::Frame) ||
            !MediaGraphShapeQuery::validPort(distributor.findOutputPort("frame"),
                MediaPortDirection::Output, MediaStreamKind::Video,
                MediaEdgeKind::RawFrame, MediaPayloadKind::Frame) ||
            !MediaGraphShapeQuery::hasExactOptionKeys(distributor.options,
                {"fanout.zero_outputs", "fanout.overflow", "fanout.epoch.authority",
                 "fanout.epoch.protocol_session", "fanout.epoch.identity_transition"}) ||
            distributor.options.value("fanout.zero_outputs") != "consume" ||
            distributor.options.value("fanout.overflow") != "recover_at_media_boundary" ||
            distributor.options.value("fanout.epoch.authority") != "protocol_session" ||
            distributor.options.value("fanout.epoch.identity_transition") != "replan_session" ||
            distributor.options.value("fanout.epoch.protocol_session") !=
                std::to_string(runtime.scheduling.initialGeneration) ||
            !exactEdge(graph, *frameSource, "frame", distributor, "frame",
                       sharedInput.frame)) {
            return invalid("video output distributor differs from shared source contract");
        }
        frameSource = &distributor;
    }
    if (!exactEdge(graph, *frameSource, "frame", *transfer.front(),
                   "frame", runtime.lineageEdgePolicies.frame) ||
        !exactEdge(graph, *transfer.front(), "frame", *timestamp.front(),
                   "frame", runtime.lineageEdgePolicies.frame) ||
        !exactEdge(graph, *timestamp.front(), "frame", *frameRate.front(),
                   "frame", runtime.lineageEdgePolicies.frame) ||
        !validPreparedFrameEdge) {
        return invalid("lossless video frame lineage policy");
    }
    return ::media::Status::success();
}

::media::Status validateScheduler(
    const MediaGraph& graph,
    const MediaNode& scheduler,
    const MediaRealtimeVideoRuntimePlan& runtime)
{
    if (scheduler.inputPorts.size() != 1 ||
        scheduler.outputPorts.size() != 2 ||
        !MediaGraphShapeQuery::validPort(
            scheduler.findInputPort("video"), MediaPortDirection::Input,
            MediaStreamKind::Video, MediaEdgeKind::EncodedPacket,
            MediaPayloadKind::Packet) ||
        !MediaGraphShapeQuery::validPort(
            scheduler.findOutputPort("activation"),
            MediaPortDirection::Output, MediaStreamKind::Metadata,
            MediaEdgeKind::Event, MediaPayloadKind::GraphEvent) ||
        !MediaGraphShapeQuery::validPort(
            scheduler.findOutputPort("scheduled_video"),
            MediaPortDirection::Output, MediaStreamKind::Video,
            MediaEdgeKind::EncodedPacket, MediaPayloadKind::Packet) ||
        MediaGraphShapeQuery::incomingEdgeCount(
            graph, scheduler.findInputPort("video")->id) != 1) {
        return invalid("scheduler ports or cardinality");
    }
    constexpr std::size_t SchedulerOptionCount = 19;
    if (scheduler.options.values().size() != SchedulerOptionCount) {
        return invalid("scheduler option cardinality");
    }
    const MediaAvSyncGraphShape shape(graph);
    const auto distributors = shape.nodes(MediaNodeKind::EncodedVideoOutputFanout);
    const auto encoders = shape.nodes(MediaNodeKind::VideoEncode);
    if (!runtime.scheduling.inputPolicy || distributors.size() != 1 || encoders.size() != 1 ||
        !exactEdge(graph, *encoders.front(), "packet", *distributors.front(), "packet", runtime.edgePolicies.synchronizedPacket) ||
        !exactEdge(graph, *distributors.front(), "packet", scheduler, "video", *runtime.scheduling.inputPolicy) ||
        distributors.front()->options.value("fanout.zero_outputs") != "consume" ||
        distributors.front()->options.value("fanout.overflow") != "recover_at_media_boundary")
        return invalid("encoded group distributor or scheduler edge contract");
    const MediaEdge* schedulerInput = nullptr;
    for (const MediaEdge& edge : graph.edges()) {
        if (edge.to.portId == scheduler.findInputPort("video")->id) {
            schedulerInput = &edge;
        }
    }
    if (!schedulerInput ||
        schedulerInput->policy != *runtime.scheduling.inputPolicy) {
        return invalid("scheduler input edge policy");
    }
    auto requireKeyFrame = requiredBoolNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.require_key_frame");
    auto maximumWait = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.maximum_wait_ns");
    auto packetCapacity = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.packet_capacity");
    auto maximumUnitBytes = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.maximum_unit_bytes");
    auto byteCapacity = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.byte_capacity");
    auto sourceNumerator = requiredPositiveIntNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.source_time_base.num");
    auto sourceDenominator = requiredPositiveIntNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.source_time_base.den");
    auto frameRateNumerator = requiredPositiveIntNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.output_frame_rate.num");
    auto frameRateDenominator = requiredPositiveIntNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.output_frame_rate.den");
    auto packetTimeBaseNumerator = requiredPositiveIntNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.packet_time_base.num");
    auto packetTimeBaseDenominator = requiredPositiveIntNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.packet_time_base.den");
    auto packetTimingMode = requiredNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.packet_timing_mode");
    auto lookahead = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.maximum_cadence_lookahead_ns");
    auto transportLead = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.transport_lead_ns");
    auto protocolPreparationLead = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.protocol_preparation_lead_ns");
    auto activationLead = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.activation_lead_ns");
    auto pacingEnabled = requiredBoolNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.pacing_enabled");
    auto initialGeneration = requiredPositiveInt64NodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.initial_generation");
    auto session = requiredNodeOption(
        &scheduler.options, "MediaVideoOutputSchedulerNode",
        "protocol_output.session");
    const char* expectedTimingMode = runtime.timing.packetTimingMode ==
            MediaRealtimeVideoPacketTimingMode::PacketDuration
        ? "packet_duration"
        : runtime.timing.packetTimingMode ==
                MediaRealtimeVideoPacketTimingMode::PlannedCadence
            ? "planned_cadence"
            : nullptr;
    if (!requireKeyFrame || !maximumWait || !packetCapacity ||
        !maximumUnitBytes || !byteCapacity || !sourceNumerator ||
        !sourceDenominator || !frameRateNumerator ||
        !frameRateDenominator || !packetTimeBaseNumerator ||
        !packetTimeBaseDenominator || !packetTimingMode ||
        !transportLead || !protocolPreparationLead || !activationLead ||
        !pacingEnabled ||
        !initialGeneration || !session ||
        !expectedTimingMode || !lookahead ||
        lookahead.value() != runtime.scheduling.maximumCadenceLookahead.nanoseconds() ||
        requireKeyFrame.value() != runtime.startup.requireKeyFrame ||
        maximumWait.value() != runtime.startup.maximumWait.nanoseconds() ||
        static_cast<std::uint64_t>(packetCapacity.value()) !=
            runtime.startup.packetCapacity ||
        static_cast<std::uint64_t>(maximumUnitBytes.value()) !=
            runtime.startup.maximumUnitBytes ||
        static_cast<std::uint64_t>(byteCapacity.value()) !=
            runtime.startup.byteCapacity ||
        sourceNumerator.value() != runtime.timing.sourceTimeBase.num ||
        sourceDenominator.value() != runtime.timing.sourceTimeBase.den ||
        frameRateNumerator.value() != runtime.timing.outputFrameRate.num ||
        frameRateDenominator.value() != runtime.timing.outputFrameRate.den ||
        packetTimeBaseNumerator.value() !=
            runtime.timing.scheduledPacketTimeBase.num ||
        packetTimeBaseDenominator.value() !=
            runtime.timing.scheduledPacketTimeBase.den ||
        packetTimingMode.value() != expectedTimingMode ||
        transportLead.value() !=
            runtime.scheduling.transportLead.nanoseconds() ||
        protocolPreparationLead.value() !=
            runtime.scheduling.protocolPreparationLead.nanoseconds() ||
        activationLead.value() !=
            runtime.scheduling.activationLead.nanoseconds() ||
        pacingEnabled.value() != runtime.scheduling.pacingEnabled ||
        static_cast<std::uint64_t>(initialGeneration.value()) !=
            runtime.scheduling.initialGeneration ||
        session.value() != runtime.sessionKey.value()) {
        return invalid("scheduler options differ from runtime product");
    }
    return ::media::Status::success();
}

::media::Status validateSeparateRtp(
    const MediaGraph& graph,
    const MediaNode& scheduler,
    const MediaRealtimeVideoRuntimePlan& runtime,
    const MediaVideoOnlySeparateRtpOutputRuntimePlan& product)
{
    const MediaAvSyncGraphShape shape(graph);
    auto cardinality = shape.requireExact({
        {MediaNodeKind::ScheduledRtpSender, 0, "legacy video RTP sender"},
        {MediaNodeKind::RtpDatagramMaterializer, 1,
         "video RTP datagram materializer"},
        {MediaNodeKind::DatagramTransportPlanSource, 1,
         "datagram transport plan source"},
        {MediaNodeKind::DatagramShaper, 0, "retired datagram shaper"},
        {MediaNodeKind::ScheduledDatagramSender, 1,
         "common scheduled datagram sender"},
        {MediaNodeKind::MpegTsDatagramMaterializer, 0,
         "MPEG-TS datagram materializer"},
        {MediaNodeKind::RtpSdpPublisher, 1, "video SDP publisher"},
        {MediaNodeKind::ProjectMpegTsPlanSource, 0, "MPEG-TS plan source"},
        {MediaNodeKind::ScheduledTsAccessUnitAdapter, 0, "TS adapter"},
        {MediaNodeKind::MpegTsRtpSdpPublisher, 0, "MP2T SDP publisher"},
        {MediaNodeKind::FileMux, 0, "MPEG-TS mux"},
        {MediaNodeKind::FileOutput, 0, "MPEG-TS byte sink"},
        {MediaNodeKind::RtpMux, 0, "legacy RTP mux"},
        {MediaNodeKind::RtpOutput, 0, "legacy RTP output"},
        {MediaNodeKind::SdpWriter, 0, "legacy SDP writer"}},
        "VideoOnly scheduled RTP output");
    if (!cardinality) return cardinality;
    if (auto datagram = MediaDatagramOutputGraphShapeValidator::validate(
            graph, *runtime.datagramTransport, runtime.sessionKey,
            MediaTranscodeStreamSet::VideoOnly,
            MediaNodeKind::RtpDatagramMaterializer, 1,
            runtime.edgePolicies); !datagram) {
        return datagram;
    }
    const MediaNode& sender =
        *shape.nodes(MediaNodeKind::RtpDatagramMaterializer).front();
    const MediaNode& sdp =
        *shape.nodes(MediaNodeKind::RtpSdpPublisher).front();
    auto decoded = MediaRtpDatagramMaterializerNodePlanCodec::decode(sender);
    if (!decoded) return ::media::Status::failure(decoded.error());
    if (decoded.value().sessionKey != runtime.sessionKey ||
        decoded.value().streamSet != MediaTranscodeStreamSet::VideoOnly ||
        decoded.value().output != product.video ||
        decoded.value().sdp != product.sdp ||
        sender.inputPorts.size() != 4 || sender.outputPorts.size() != 2 ||
        !MediaGraphShapeQuery::validPort(sender.findInputPort("activation"),
                   MediaPortDirection::Input, MediaStreamKind::Metadata,
                   MediaEdgeKind::Event, MediaPayloadKind::GraphEvent) ||
        !MediaGraphShapeQuery::validPort(sender.findInputPort("codec"), MediaPortDirection::Input,
                   MediaStreamKind::Video, MediaEdgeKind::Metadata,
                   MediaPayloadKind::CodecParameters) ||
        !MediaGraphShapeQuery::validPort(sender.findInputPort("scheduled"),
                   MediaPortDirection::Input, MediaStreamKind::Video,
                   MediaEdgeKind::EncodedPacket, MediaPayloadKind::Packet) ||
        !MediaGraphShapeQuery::validPort(sender.findOutputPort("description"),
                   MediaPortDirection::Output, MediaStreamKind::Metadata,
                   MediaEdgeKind::Event, MediaPayloadKind::GraphEvent) ||
        sdp.inputPorts.size() != 1 || !sdp.outputPorts.empty() ||
        !MediaGraphShapeQuery::validPort(sdp.findInputPort("video"), MediaPortDirection::Input,
                   MediaStreamKind::Metadata, MediaEdgeKind::Event,
                   MediaPayloadKind::GraphEvent) ||
        !MediaGraphShapeQuery::hasExactOptionKeys(sdp.options, {"sdp.path", "sdp.stream_set"}) ||
        sdp.options.value("sdp.path") != product.sdp.path ||
        !MediaGraphShapeQuery::matchesStreamSetOption(
            sdp.options, "sdp.stream_set",
            MediaTranscodeStreamSet::VideoOnly)) {
        return invalid("scheduled RTP nodes differ from runtime product");
    }
    const MediaEdge* activation = MediaGraphShapeQuery::singleEdge(
        graph, scheduler.findOutputPort("activation")->id,
        sender.findInputPort("activation")->id);
    const MediaEdge* scheduled = MediaGraphShapeQuery::singleEdge(
        graph, scheduler.findOutputPort("scheduled_video")->id,
        sender.findInputPort("scheduled")->id);
    const MediaEdge* description = MediaGraphShapeQuery::singleEdge(
        graph, sender.findOutputPort("description")->id,
        sdp.findInputPort("video")->id);
    const MediaEdge* codec = exactCodecEdge(
        graph, *sender.findInputPort("codec"), MediaNodeKind::VideoEncode,
        MediaStreamKind::Video, runtime.edgePolicies.metadata);
    if (!activation || !scheduled || !description ||
        !codec ||
        activation->policy != runtime.edgePolicies.atomicMetadata ||
        scheduled->policy != runtime.edgePolicies.atomicVideoPacket ||
        description->policy != runtime.edgePolicies.metadata) {
        return invalid("scheduled RTP edges differ from runtime product");
    }
    return ::media::Status::success();
}

::media::Status validateProjectMpegTs(
    const MediaGraph& graph,
    const MediaNode& scheduler,
    const MediaRealtimeVideoRuntimePlan& runtime,
    const MediaProjectMpegTsRuntimeOutputPlan& product)
{
    const bool udp =
        std::holds_alternative<MediaMpegTsUdpOutputPlan>(product.transport);
    const MediaAvSyncGraphShape shape(graph);
    auto cardinality = shape.requireExact({
        {MediaNodeKind::ScheduledRtpSender, 0, "legacy video RTP sender"},
        {MediaNodeKind::RtpDatagramMaterializer, 0,
         "RTP datagram materializer"},
        {MediaNodeKind::RtpSdpPublisher, 0, "RTP SDP publisher"},
        {MediaNodeKind::ProjectMpegTsPlanSource, 1, "MPEG-TS plan source"},
        {MediaNodeKind::ScheduledTsAccessUnitAdapter, 1, "TS adapter"},
        {MediaNodeKind::MpegTsRtpSdpPublisher, udp ? 0u : 1u,
         "MP2T SDP publisher"},
        {MediaNodeKind::ScheduledDatagramSender, 1,
         "common scheduled datagram sender"},
        {MediaNodeKind::DatagramTransportPlanSource, 1,
         "datagram transport plan source"},
        {MediaNodeKind::DatagramShaper, 0, "retired datagram shaper"},
        {MediaNodeKind::MpegTsDatagramMaterializer, 1,
         "MPEG-TS datagram materializer"},
        {MediaNodeKind::FileMux, 1, "MPEG-TS mux"},
        {MediaNodeKind::FileOutput, 0, "legacy MPEG-TS byte sink"},
        {MediaNodeKind::RtpMux, 0, "legacy RTP mux"},
        {MediaNodeKind::RtpOutput, 0, "legacy RTP output"},
        {MediaNodeKind::SdpWriter, 0, "legacy SDP writer"}},
        "VideoOnly Project MPEG-TS output");
    if (!cardinality) return cardinality;
    if (auto datagram = MediaDatagramOutputGraphShapeValidator::validate(
            graph, *runtime.datagramTransport, runtime.sessionKey,
            MediaTranscodeStreamSet::VideoOnly,
            MediaNodeKind::MpegTsDatagramMaterializer, 1,
            runtime.edgePolicies); !datagram) {
        return datagram;
    }
    if (product.muxSessionKind != MediaMuxSessionKind::ProjectMpegTs ||
        !product.protocol.muxPlan().videoOnlyProgram() ||
        product.protocol.muxPlan().audioVideoProgram()) {
        return invalid("MPEG-TS product stream set");
    }
    const MediaNode& source =
        *shape.nodes(MediaNodeKind::ProjectMpegTsPlanSource).front();
    const MediaNode& adapter =
        *shape.nodes(MediaNodeKind::ScheduledTsAccessUnitAdapter).front();
    const MediaNode& mux = *shape.nodes(MediaNodeKind::FileMux).front();
    auto decoded = MediaProjectMpegTsPlanSourceNodePlanCodec::decode(source);
    if (!decoded) return ::media::Status::failure(decoded.error());
    if (auto exact =
            MediaProjectMpegTsPlanSourceNodePlanCodec::validateAgainstPlanner(
                decoded.value(), runtime.sessionKey,
                MediaTranscodeStreamSet::VideoOnly, product);
        !exact) return exact;
    if (source.inputPorts.size() != 2 || source.outputPorts.size() != 1 ||
        !MediaGraphShapeQuery::validPort(source.findInputPort("activation"),
                   MediaPortDirection::Input, MediaStreamKind::Metadata,
                   MediaEdgeKind::Event, MediaPayloadKind::GraphEvent) ||
        !MediaGraphShapeQuery::validPort(source.findOutputPort("plan"),
                   MediaPortDirection::Output, MediaStreamKind::Metadata,
                   MediaEdgeKind::Metadata,
                   MediaPayloadKind::ProjectMpegTsRuntimePlan)) {
        return invalid("MPEG-TS plan source differs from runtime product");
    }
    if (adapter.inputPorts.size() != 2 || adapter.outputPorts.size() != 1 ||
        !MediaGraphShapeQuery::hasExactOptionKeys(adapter.options,
                   {"scheduled_ts_adapter.session",
                    "scheduled_ts_adapter.stream_set"}) ||
        adapter.options.value("scheduled_ts_adapter.session") !=
            runtime.sessionKey.value() ||
        !MediaGraphShapeQuery::matchesStreamSetOption(
            adapter.options, "scheduled_ts_adapter.stream_set",
            MediaTranscodeStreamSet::VideoOnly) ||
        !MediaGraphShapeQuery::validPort(adapter.findInputPort("plan"),
                   MediaPortDirection::Input, MediaStreamKind::Metadata,
                   MediaEdgeKind::Metadata,
                   MediaPayloadKind::ProjectMpegTsRuntimePlan) ||
        !MediaGraphShapeQuery::validPort(adapter.findInputPort("scheduled"),
                   MediaPortDirection::Input, MediaStreamKind::Video,
                   MediaEdgeKind::EncodedPacket, MediaPayloadKind::Packet) ||
        !MediaGraphShapeQuery::validPort(adapter.findOutputPort("packet"),
                   MediaPortDirection::Output, MediaStreamKind::Any,
                   MediaEdgeKind::EncodedPacket,
                   MediaPayloadKind::TsAccessUnit)) {
        return invalid("MPEG-TS adapter differs from runtime product");
    }
    auto muxSessionKind = parseMediaMuxSessionKindOption(
        mux.options.value(MediaTranscodeOptionKey::MuxSessionKind));
    if (!MediaGraphShapeQuery::hasExactOptionKeys(mux.options,
                   {MediaTranscodeOptionKey::MuxExpectVideo,
                    MediaTranscodeOptionKey::MuxExpectAudio,
                    MediaTranscodeOptionKey::MuxSessionKind}) ||
        mux.options.value(MediaTranscodeOptionKey::MuxExpectVideo) != "1" ||
        mux.options.value(MediaTranscodeOptionKey::MuxExpectAudio) != "0" ||
        !muxSessionKind ||
        muxSessionKind.value() != MediaMuxSessionKind::ProjectMpegTs) {
        return invalid("MPEG-TS mux options differ from runtime product");
    }
    if (mux.outputPorts.size() != 1 || mux.inputPorts.size() != 3) {
        return invalid("MPEG-TS mux port count differs from runtime product");
    }
    if (!MediaGraphShapeQuery::validPort(mux.findInputPort("codec"), MediaPortDirection::Input,
                   MediaStreamKind::Any, MediaEdgeKind::Metadata,
                   MediaPayloadKind::CodecParameters) ||
        !MediaGraphShapeQuery::validPort(mux.findInputPort("packet"), MediaPortDirection::Input,
                   MediaStreamKind::Any, MediaEdgeKind::EncodedPacket,
                   MediaPayloadKind::TsAccessUnit) ||
        !MediaGraphShapeQuery::validPort(mux.findInputPort("plan"), MediaPortDirection::Input,
                   MediaStreamKind::Metadata, MediaEdgeKind::Metadata,
                   MediaPayloadKind::ProjectMpegTsRuntimePlan) ||
        !MediaGraphShapeQuery::validPort(
            mux.findOutputPort("batch"), MediaPortDirection::Output,
            MediaStreamKind::Metadata,
            MediaEdgeKind::ScheduledDatagramBatch,
            MediaPayloadKind::MpegTsProtocolDatagramBatch)) {
        return invalid("MPEG-TS mux port types differ from runtime product");
    }
    const MediaEdge* activation = MediaGraphShapeQuery::singleEdge(
        graph, scheduler.findOutputPort("activation")->id,
        source.findInputPort("activation")->id);
    const MediaEdge* scheduled = MediaGraphShapeQuery::singleEdge(
        graph, scheduler.findOutputPort("scheduled_video")->id,
        adapter.findInputPort("scheduled")->id);
    const MediaEdge* sourceToAdapter = MediaGraphShapeQuery::singleEdge(
        graph, source.findOutputPort("plan")->id,
        adapter.findInputPort("plan")->id);
    const MediaEdge* sourceToMux = MediaGraphShapeQuery::singleEdge(
        graph, source.findOutputPort("plan")->id,
        mux.findInputPort("plan")->id);
    const MediaEdge* packet = MediaGraphShapeQuery::singleEdge(
        graph, adapter.findOutputPort("packet")->id,
        mux.findInputPort("packet")->id);
    const MediaEdge* codec = exactCodecEdge(
        graph, *mux.findInputPort("codec"), MediaNodeKind::VideoEncode,
        MediaStreamKind::Video, runtime.edgePolicies.metadata);
    if (!activation || !scheduled || !sourceToAdapter || !sourceToMux ||
        !packet || !codec ||
        activation->policy != runtime.edgePolicies.atomicMetadata ||
        scheduled->policy != runtime.edgePolicies.synchronizedPacket ||
        sourceToAdapter->policy != runtime.edgePolicies.atomicMetadata ||
        sourceToMux->policy != runtime.edgePolicies.atomicMetadata ||
        packet->policy != runtime.edgePolicies.synchronizedPacket) {
        return invalid("MPEG-TS edges differ from runtime product");
    }
    const MediaNode& materializer =
        *shape.nodes(MediaNodeKind::MpegTsDatagramMaterializer).front();
    const MediaEdge* planToMaterializer = MediaGraphShapeQuery::singleEdge(
        graph, source.findOutputPort("plan")->id,
        materializer.findInputPort("protocol_plan")->id);
    const MediaEdge* batchToMaterializer = MediaGraphShapeQuery::singleEdge(
        graph, mux.findOutputPort("batch")->id,
        materializer.findInputPort("protocol_batch")->id);
    if (materializer.inputPorts.size() != 3 ||
        materializer.outputPorts.size() != 1 ||
        !MediaGraphShapeQuery::validPort(
            materializer.findInputPort("protocol_plan"),
            MediaPortDirection::Input, MediaStreamKind::Metadata,
            MediaEdgeKind::Metadata,
            MediaPayloadKind::ProjectMpegTsRuntimePlan) ||
        !MediaGraphShapeQuery::validPort(
            materializer.findInputPort("protocol_batch"),
            MediaPortDirection::Input, MediaStreamKind::Metadata,
            MediaEdgeKind::ScheduledDatagramBatch,
            MediaPayloadKind::MpegTsProtocolDatagramBatch) ||
        !planToMaterializer || !batchToMaterializer ||
        planToMaterializer->policy != runtime.edgePolicies.atomicMetadata ||
        batchToMaterializer->policy !=
            runtime.edgePolicies.synchronizedPacket) {
        return invalid("MPEG-TS materializer differs from runtime product");
    }
    if (udp) {
        return product.protocol.muxPlan().parameters().transportKind ==
                MediaOutputTransportKind::UdpDatagrams
            ? ::media::Status::success()
            : invalid("MPEG-TS UDP transport differs from runtime product");
    }
    const auto* rtp = std::get_if<MediaMpegTsRtpOutputPlan>(
        &product.transport);
    const MediaNode& publisher =
        *shape.nodes(MediaNodeKind::MpegTsRtpSdpPublisher).front();
    if (!rtp ||
        product.protocol.muxPlan().parameters().transportKind !=
            MediaOutputTransportKind::RtpAvp ||
        !MediaGraphShapeQuery::hasExactOptionKeys(publisher.options,
                   {"mpegts_rtp_sdp.session",
                    "mpegts_rtp_sdp.stream_set"}) ||
        publisher.options.value("mpegts_rtp_sdp.session") !=
            runtime.sessionKey.value() ||
        !MediaGraphShapeQuery::matchesStreamSetOption(
            publisher.options, "mpegts_rtp_sdp.stream_set",
            MediaTranscodeStreamSet::VideoOnly) ||
        publisher.inputPorts.size() != 1 ||
        !publisher.outputPorts.empty() ||
        !MediaGraphShapeQuery::validPort(publisher.findInputPort("plan"),
                   MediaPortDirection::Input, MediaStreamKind::Metadata,
                   MediaEdgeKind::Metadata,
                   MediaPayloadKind::ProjectMpegTsRuntimePlan)) {
        return invalid("MPEG-TS RTP transport differs from runtime product");
    }
    const MediaEdge* planToPublisher = MediaGraphShapeQuery::singleEdge(
        graph, source.findOutputPort("plan")->id,
        publisher.findInputPort("plan")->id);
    return planToPublisher &&
            planToPublisher->policy == runtime.edgePolicies.atomicMetadata
        ? ::media::Status::success()
        : invalid("MPEG-TS RTP transport edges differ from runtime product");
}

::media::Status validateRtspPublication(
    const MediaGraph& graph, const MediaRealtimeVideoRuntimePlan& runtime,
    const MediaRtspPublicationPlan& publication)
{
    const MediaAvSyncGraphShape shape(graph);
    const auto resources = shape.nodes(MediaNodeKind::FileOutput);
    const auto muxers = shape.nodes(MediaNodeKind::FileMux);
    const auto encoders = shape.nodes(MediaNodeKind::VideoEncode);
    const auto distributors = shape.nodes(MediaNodeKind::EncodedVideoOutputFanout);
    if (resources.size() != 1 || muxers.size() != 1 ||
        encoders.size() != 1 || !distributors.empty())
        return invalid("RTSP publication requires one resource, muxer and directly connected encoder");
    const auto& resource = *resources.front();
    const auto& mux = *muxers.front();
    const auto resourceKind = parseMediaOutputResourceKindOption(
        resource.options.value(MediaTranscodeOptionKey::OutputResourceKind));
    const auto sessionKind = parseMediaMuxSessionKindOption(
        mux.options.value(MediaTranscodeOptionKey::MuxSessionKind));
    if (!resourceKind || resourceKind.value() != MediaOutputResourceKind::FFmpegFormatContext ||
        !sessionKind || sessionKind.value() != MediaMuxSessionKind::FFmpegFile ||
        resource.options.value("format") != "rtsp" || resource.options.value("url") != publication.url ||
        resource.options.value("rtsp_transport") != publication.transportName() ||
        mux.options.value("rtsp_transport") != publication.transportName() ||
        mux.options.value("rtsp_recovery_io_ns") != std::to_string(publication.recoveryIoBudgetNs) ||
        mux.options.value(MediaTranscodeOptionKey::MuxExpectVideo) != "1" ||
        mux.options.value(MediaTranscodeOptionKey::MuxExpectAudio) != "0")
        return invalid("RTSP resource or stream bindings differ from publication plan");
    for (const auto name : {"resource", "codec", "packet"}) {
        const auto* port = mux.findInputPort(name);
        if (!port || !MediaGraphShapeQuery::singleIncomingEdge(graph, port->id))
            return invalid("RTSP muxer requires exactly one resource, codec and packet input");
    }
    if (!exactEdge(graph, resource, "resource", mux, "resource",
                   runtime.edgePolicies.metadata) ||
        !exactCodecEdge(graph, *mux.findInputPort("codec"), MediaNodeKind::VideoEncode,
                        MediaStreamKind::Video, runtime.edgePolicies.metadata) ||
        !exactEdge(graph, *encoders.front(), "packet", mux, "packet", runtime.edgePolicies.videoMux))
        return invalid("RTSP encoder-to-mux edges differ from publication plan");
    return ::media::Status::success();
}

::media::Status validateVideoGraph(
    const MediaGraph& graph,
    const MediaRealtimeVideoRuntimePlan& runtime,
    const std::optional<MediaRealtimeRtpTransportPlan>& inputTransport,
    const MediaVideoLineageEdgePolicySet& sharedInput)
{
    if (!runtime.sessionKey.valid()) return invalid("protocol session");
    if (auto valid = validateRawRtpInput(graph, inputTransport);
        !valid) {
        return valid;
    }
    if (auto valid = validateLineageEdges(graph, runtime, sharedInput); !valid) {
        return valid;
    }
    const MediaNode* scheduler = nullptr;
    for (const MediaNode& node : graph.nodes()) {
        if (audioOrAvNode(node.kind)) return invalid("audio or A/V node");
        if (legacyOutputNode(node.kind)) return invalid("legacy output node");
        if (node.kind == MediaNodeKind::VideoOutputScheduler) {
            if (scheduler) return invalid("duplicate video scheduler");
            scheduler = &node;
        }
        for (const MediaPort& port : node.inputPorts) {
            if (port.streamKind == MediaStreamKind::Audio) {
                return invalid("audio input port");
            }
        }
        for (const MediaPort& port : node.outputPorts) {
            if (port.streamKind == MediaStreamKind::Audio) {
                return invalid("audio output port");
            }
        }
    }
    if (const auto* publication = std::get_if<MediaRtspPublicationPlan>(&runtime.outputAdapter)) {
        if (runtime.datagramTransport || scheduler) return invalid("RTSP publication has a datagram scheduler or transport");
        return validateRtspPublication(graph, runtime, *publication);
    }
    if (!runtime.datagramTransport) return invalid("missing datagram transport");
    if (!scheduler) return invalid("missing video scheduler");
    if (auto valid = validateScheduler(graph, *scheduler, runtime); !valid) {
        return valid;
    }
    if (const auto* separate =
            std::get_if<MediaVideoOnlySeparateRtpOutputRuntimePlan>(
                &runtime.outputAdapter)) {
        return validateSeparateRtp(graph, *scheduler, runtime, *separate);
    }
    if (const auto* mpegTs =
            std::get_if<MediaProjectMpegTsRuntimeOutputPlan>(
                &runtime.outputAdapter)) {
        return validateProjectMpegTs(graph, *scheduler, runtime, *mpegTs);
    }
    return invalid("unknown output adapter variant");
}

} // namespace

::media::Status MediaRealtimeVideoGraphShapeValidator::validate(
    const MediaGraph& graph,
    const MediaRealtimeVideoRuntimeBinding& binding)
{
    return validateVideoGraph(graph, binding.runtime, binding.inputTransport, binding.runtime.lineageEdgePolicies);
}

::media::Status MediaRealtimeVideoGraphShapeValidator::validateOutputBranch(
    const MediaGraph& graph,
    std::span<const MediaNodeId> outputNodes,
    const MediaRealtimeVideoSessionFacts& sharedInput,
    const MediaRealtimeVideoRuntimePlan& output)
{
    if (outputNodes.empty()) return invalid("empty output branch");
    std::vector<MediaNodeId> retained(outputNodes.begin(), outputNodes.end());
    const auto contains = [&](MediaNodeId id) {
        return std::find(retained.begin(), retained.end(), id) != retained.end();
    };
    for (std::size_t index = 0; index < outputNodes.size(); ++index) {
        const auto* node = graph.findNode(outputNodes[index]);
        if (!node || node->kind == MediaNodeKind::VideoDecode ||
            node->kind == MediaNodeKind::VideoOutputFanout ||
            node->kind == MediaNodeKind::RawRtpInput ||
            node->kind == MediaNodeKind::RtpControlOutput ||
            node->kind == MediaNodeKind::RealtimeInput ||
            std::find(outputNodes.begin(), outputNodes.begin() + index, outputNodes[index]) !=
                outputNodes.begin() + index) {
            return invalid("output branch redeclares its shared input or has duplicate nodes");
        }
    }
    // Walk only incoming dependencies. Other outputs of a shared source are
    // not part of this output's authority or resource contract.
    for (std::size_t index = 0; index < retained.size(); ++index) {
        const auto target = retained[index];
        for (const auto& edge : graph.edges()) {
            if (edge.to.nodeId == target && !contains(edge.from.nodeId)) {
                retained.push_back(edge.from.nodeId);
            }
        }
    }
    std::vector<MediaNodeId> excluded;
    for (const auto& node : graph.nodes()) {
        if (!contains(node.id)) excluded.push_back(node.id);
    }
    auto projection = graph;
    projection.removeNodes(excluded);
    return validateVideoGraph(projection, output, sharedInput.input.rtpTransport, sharedInput.lineageEdgePolicies);
}

::media::Status MediaRealtimeVideoGraphShapeValidator::validateAbsent(
    const MediaGraph& graph)
{
    for (const MediaNode& node : graph.nodes()) {
        if (node.kind == MediaNodeKind::VideoOutputScheduler) {
            return ::media::Status::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Non-VideoOnly graph rejects a video scheduler"));
        }
    }
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
