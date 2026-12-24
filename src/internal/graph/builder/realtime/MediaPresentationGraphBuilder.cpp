#include "MediaPresentationGraphBuilder.h"
#include "internal/graph/planner/realtime/MediaPacketPresentationResourcePlanner.h"
#include "internal/graph/nodes/metadata/CodecResolverNode.h"
#include "internal/graph/nodes/video/VideoDecodeNode.h"
#include "internal/graph/nodes/video/VideoFilterNode.h"
#include "internal/graph/builder/MediaVideoPlanOptionApplier.h"
#include "MediaRealtimeInputGraphBuilder.h"
#include "internal/graph/builder/segments/MediaVideoTranscodeBranchBuilder.h"
#include "internal/graph/planner/realtime/MediaPacketPresentationSource.h"
#include "internal/graph/planner/realtime/MediaGraphFrameCreditContractPlanner.h"
#include "internal/graph/planner/realtime/MediaGraphPayloadProducerRegistryCompiler.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"

namespace media::ffmpeg::graph {

Result<MediaPresentationSourceNodes> MediaPresentationGraphBuilder::appendPacketSource(
    MediaGraph& graph, const MediaPacketPresentationSource& source)
{
    using Nodes = Result<MediaPresentationSourceNodes>;
    if ((source.video.filterActive && (!source.video.filterReadiness || !source.video.filterExecution)) ||
        !source.decoder || !source.ingress.valid() ||
        source.ingress.kind() != (source.type == RealtimeInputType::Url ? MediaPreparedRealtimeInputKind::Generic :
            source.input.mpegTs ? MediaPreparedRealtimeInputKind::MpegTs : MediaPreparedRealtimeInputKind::RawRtp))
        return Nodes::failure(ErrorInfo::notInitialized("Incomplete prepared packet display source"));
    const auto stream = source.stream.streamIndex;
    auto input = MediaRealtimeInputGraphBuilder::appendVideoPackets(graph, "input",
        source.type, source.input, stream, MediaBranchMode::TranscodeFrame,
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
    const auto& decoded = decoder.value().frame;
    if (!source.video.filterActive)
        return Nodes::success({endpoints.videoFormat.node, endpoints.videoPacketProducer,
            decoder.value().codecResolver, decoded.node, decoded});
    auto copy = MediaVideoTranscodeBranchBuilder::addSourceCopy(graph, options.prefix,
        *source.video.filterExecution);
    if (!copy) return Nodes::failure(copy.error());
    if (auto status = MediaVideoPlanOptionApplier::applySourceCopyFacts(graph, copy.value(),
            source.video.decoder.outputFrame, source.video.filter.outputFrame,
            *source.video.filterExecution, source.video.filterImplementation); !status)
        return Nodes::failure(status.error());
    if (auto status = MediaVideoPlanOptionApplier::applyReadiness(graph, copy.value(),
            *source.video.filterReadiness); !status) return Nodes::failure(status.error());
    if (!graph.connect(decoded.node, decoded.port, copy.value(), "frame",
            options.prefix + ".decoded", source.edges.synchronizedVideoFrame).isValid())
        return Nodes::failure(ErrorInfo::internalError("Cannot bind display isolation filter"));
    return Nodes::success({endpoints.videoFormat.node, endpoints.videoPacketProducer,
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
    MediaPacketPresentationSource source, MediaPresentationBranch display)
{
    using Built = Result<MediaPresentationGraph>;
    MediaPresentationGraph result;
    auto& graph = result.executable.graph;
    auto appended = appendPacketSource(graph, source);
    if (!appended) return Built::failure(appended.error());
    const auto& nodes = appended.value();
    const auto retained = display.retainedFrames;
    auto sink = append(graph, "output.display", nodes.frame, std::nullopt, std::move(display));
    if (!sink) return Built::failure(sink.error());
    auto planned = MediaPacketPresentationResourcePlanner::plan(graph, source,
        nodes.packetProducer, nodes.decoder, nodes.frame.node, retained);
    if (!planned) return Built::failure(planned.error());
    auto& resources = planned.value();
    if (!graph.setPayloadCreditPlan(std::move(resources.credits)))
        return Built::failure(ErrorInfo::internalError("Packet presentation payload binding failed"));
    auto budget = MediaPreparationStorageBudget::create(resources.referenceBytes,
        MediaStandalonePreparationStorage{}, MediaStorageReleaseUnobserved{});
    if (!budget) return Built::failure(budget.error());
    auto references = MediaPreparationMemoryResource::create(budget.value());
    if (!references) return Built::failure(references.error());
    auto resolver = std::make_unique<CodecResolverNode>(nodes.resolver);
    auto decoder = std::make_unique<VideoDecodeNode>(nodes.decoder);
    if (auto status = resolver->bindPreparedDecoder(std::move(source.decoder)); !status)
        return Built::failure(status.error());
    if (auto status = decoder->bindSourceReferenceResource(references.value()); !status)
        return Built::failure(status.error());
    result.sourceNodes.push_back(std::move(resolver));
    result.sourceNodes.push_back(std::move(decoder));
    if (source.video.filterActive) {
        auto filter = std::make_unique<VideoFilterNode>(nodes.frame.node);
        if (auto status = filter->bindSourceReferenceResource(references.value()); !status)
            return Built::failure(status.error());
        result.sourceNodes.push_back(std::move(filter));
    }
    result.executable.inputBindings.push_back({nodes.input, *source.ingress.kind(),
        std::move(source.ingress)});
    result.sink = std::move(sink).value();
    result.threading = resources.threading;
    return Built::success(std::move(result));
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
