#include "MediaPresentationGraphBuilder.h"
#include "internal/graph/builder/MediaVideoPlanOptionApplier.h"
#include "MediaRealtimeInputGraphBuilder.h"
#include "internal/graph/builder/segments/MediaVideoTranscodeBranchBuilder.h"
#include "internal/graph/planner/realtime/MediaRtpPresentationSource.h"
#include "internal/graph/planner/realtime/MediaGraphFrameCreditContractPlanner.h"
#include "internal/graph/planner/realtime/MediaGraphPayloadProducerRegistryCompiler.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"

namespace media::ffmpeg::graph {

Result<MediaPresentationSourceNodes> MediaPresentationGraphBuilder::appendRtpSource(
    MediaGraph& graph, const MediaRtpPresentationSource& source)
{
    using Nodes = Result<MediaPresentationSourceNodes>;
    if (!source.video.filterReadiness || !source.video.filterExecution || !source.decoder || !source.ingress.valid())
        return Nodes::failure(ErrorInfo::notInitialized("Incomplete prepared RTP display source"));
    const auto stream = source.raw.video.streamIndex;
    auto input = MediaRealtimeInputGraphBuilder::appendVideoPackets(graph, "input",
        RealtimeInputType::RtpPort, source.input, stream, MediaBranchMode::TranscodeFrame,
        {source.edges, source.edges.synchronizedPacket, false});
    if (!input) return Nodes::failure(input.error());
    const auto& endpoints = input.value();
    MediaVideoSourceBranchOptions options;
    options.prefix = "input.video";
    options.plan = source.video;
    options.sourceStreamIndex = stream;
    options.timing = source.timing;
    options.queues = source.queues;
    options.edgePolicies = source.edges;
    options.inputStartRequiresKeyFrame = source.requireKeyFrame;
    options.formatSourceNode = endpoints.videoFormat.node;
    options.formatSourcePort = endpoints.videoFormat.port;
    options.packetSourceNode = endpoints.videoPacket.node;
    options.packetSourcePort = endpoints.videoPacket.port;
    auto decoder = MediaVideoTranscodeBranchBuilder::buildSourceDecoder(graph, options, std::nullopt);
    if (!decoder) return Nodes::failure(decoder.error());
    auto copy = MediaVideoTranscodeBranchBuilder::addSourceCopy(graph, options.prefix,
        *source.video.filterExecution);
    if (!copy) return Nodes::failure(copy.error());
    if (auto status = MediaVideoPlanOptionApplier::applySourceCopyFacts(graph, copy.value(),
            source.video.decoder.outputFrame, source.video.filter.outputFrame,
            *source.video.filterExecution, source.video.filterImplementation); !status)
        return Nodes::failure(status.error());
    if (auto status = MediaVideoPlanOptionApplier::applyReadiness(graph, copy.value(),
            *source.video.filterReadiness); !status) return Nodes::failure(status.error());
    const auto& decoded = decoder.value().frame;
    if (!graph.connect(decoded.node, decoded.port, copy.value(), "frame",
            options.prefix + ".decoded", source.edges.synchronizedVideoFrame).isValid())
        return Nodes::failure(ErrorInfo::internalError("Cannot bind display isolation filter"));
    return Nodes::success({endpoints.videoFormat.node, endpoints.videoPacket.node,
        decoder.value().codecResolver, decoded.node, {copy.value(), "frame"}});
}

Result<std::unique_ptr<VideoPresentationNode>> MediaPresentationGraphBuilder::append(
    MediaGraph& graph, const std::string& name, const MediaEndpoint& frame,
    const std::optional<MediaEndpoint>& format, MediaPresentationBranch branch)
{
    using Sink = Result<std::unique_ptr<VideoPresentationNode>>;
    if (name.empty() || !branch.target || !frame.valid() || (format && !format->valid()))
        return Sink::failure(ErrorInfo::invalidArgument("incomplete presentation branch"));
    const auto sink = graph.addNode(MediaNodeKind::VideoPresentation, name, "Video presentation");
    if (!sink.isValid() ||
        !graph.addInputPort(sink, "frame", MediaStreamKind::Video, MediaEdgeKind::RawFrame,
            MediaPayloadKind::Frame).isValid() ||
        !graph.connect(frame.node, frame.port, sink, "frame", name + ".frame", branch.frameEdge).isValid())
        return Sink::failure(ErrorInfo::internalError("cannot bind presentation frame"));
    if (format && (!graph.addInputPort(sink, "format", MediaStreamKind::Metadata, MediaEdgeKind::Metadata,
            MediaPayloadKind::FormatContext).isValid() ||
        !graph.connect(format->node, format->port, sink, "format", name + ".format", branch.formatEdge).isValid()))
        return Sink::failure(ErrorInfo::internalError("cannot bind presentation format"));
    return Sink::success(std::make_unique<VideoPresentationNode>(sink, std::move(branch.target)));
}

Result<MediaPresentationGraph> MediaPresentationGraphBuilder::build(
    MediaPreparedRealtimeInput input, MediaPresentationPlan plan)
{
    using Built = Result<MediaPresentationGraph>;
    if (!input.captureFacts() ||
        plan.frameBytes != input.captureFacts()->videoImageBytes)
        return Built::failure(ErrorInfo::invalidArgument("unmatched prepared input and presentation plan"));
    MediaPresentationGraph result;
    auto& graph = result.executable.graph;
    auto endpoints = MediaRealtimeInputGraphBuilder::appendCapture(graph, "input",
        MediaCaptureInputPlan{plan.captureBuffers, false, std::nullopt});
    if (!endpoints) return Built::failure(endpoints.error());
    const auto& source = endpoints.value().videoFrame;
    auto sink = append(graph, "output.display", source, endpoints.value().videoFormat, std::move(plan.display));
    if (!sink) return Built::failure(sink.error());
    const auto* producer = graph.findNode(source.node);
    if (!producer) return Built::failure(ErrorInfo::internalError("presentation source absent"));
    auto contract = MediaGraphFrameCreditContractPlanner::plan(*producer,
        MediaStreamKind::Video, plan.frameBytes);
    if (!contract) return Built::failure(contract.error());
    auto bytes = MediaCheckedArithmetic::multiply(plan.frameBytes, plan.retainedFrames,
        "presentation frame residence");
    if (!bytes) return Built::failure(bytes.error());
    const MediaGraphPayloadProducerFact fact{source.node, MediaStreamKind::Video,
        MediaPayloadKind::Frame, plan.frameBytes, contract.value(), "prepared-capture-frame-footprint"};
    auto credits = MediaGraphPayloadProducerRegistryCompiler::compile(graph, {&fact, 1},
        bytes.value(), plan.retainedFrames, {});
    if (!credits) return Built::failure(credits.error());
    if (!graph.setPayloadCreditPlan(std::move(credits).value()))
        return Built::failure(ErrorInfo::internalError("presentation payload credit binding failed"));
    result.executable.inputBindings.push_back({source.node, MediaPreparedRealtimeInputKind::Capture,
        std::move(input)});
    result.sink = std::move(sink).value();
    result.threading = plan.threading;
    return Built::success(std::move(result));
}
} // namespace media::ffmpeg::graph
