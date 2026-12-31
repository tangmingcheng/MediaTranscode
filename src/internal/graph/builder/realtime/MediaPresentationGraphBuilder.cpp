#include "MediaPresentationGraphBuilder.h"
#include "internal/graph/planner/realtime/MediaPacketPresentationResourcePlanner.h"
#include "internal/graph/nodes/metadata/CodecResolverNode.h"
#include "internal/graph/nodes/video/VideoDecodeNode.h"
#include "internal/graph/runtime/factory/MediaRuntimeNodeFactory.h"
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
    auto decoder = MediaVideoTranscodeBranchBuilder::buildSourceDecoder(graph, options, source.decoderProduct);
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

Result<MediaPresentationSinks> MediaPresentationGraphBuilder::append(
    MediaGraph& graph, const MediaEndpoint& frame, const std::optional<MediaEndpoint>& format,
    MediaPresentationBranches branches)
{
    using Sinks = Result<MediaPresentationSinks>;
    if (branches.targets.empty() || !frame.valid() || (format && !format->valid()))
        return Sinks::failure(ErrorInfo::invalidArgument("incomplete presentation branches"));
    MediaPresentationSinks sinks;
    sinks.reserve(branches.targets.size());
    for (auto& [portId, target] : branches.targets) {
        if (!target || portId.empty())
            return Sinks::failure(ErrorInfo::invalidArgument("unbound presentation target"));
        const auto name = MediaPresentationPlanner::sinkIdentity(sinks.size());
        const auto sink = graph.addNode(MediaNodeKind::VideoPresentation, name, "Video presentation");
        if (!sink.isValid() ||
            !graph.addInputPort(sink, "frame", MediaStreamKind::Video, MediaEdgeKind::RawFrame,
                MediaPayloadKind::Frame).isValid() ||
            !graph.connect(frame.node, frame.port, sink, "frame", name + ".frame", branches.frameEdge).isValid())
            return Sinks::failure(ErrorInfo::internalError("cannot bind presentation frame"));
        if (format && (!graph.addInputPort(sink, "format", MediaStreamKind::Metadata, MediaEdgeKind::Metadata,
                MediaPayloadKind::FormatContext).isValid() ||
            !graph.connect(format->node, format->port, sink, "format", name + ".format", branches.formatEdge).isValid()))
            return Sinks::failure(ErrorInfo::internalError("cannot bind presentation format"));
        sinks.push_back(std::make_unique<VideoPresentationNode>(sink, std::move(portId), std::move(target)));
    }
    return Sinks::success(std::move(sinks));
}

Result<MediaPresentationGraph> MediaPresentationGraphBuilder::build(
    MediaPacketPresentationSource source, MediaPresentationBranches display)
{
    using Built = Result<MediaPresentationGraph>;
    MediaPresentationGraph result;
    auto& graph = result.executable.graph;
    auto appended = appendPacketSource(graph, source);
    if (!appended) return Built::failure(appended.error());
    const auto& nodes = appended.value();
    const auto retained = display.retainedFrames;
    auto sinks = append(graph, nodes.frame, std::nullopt, std::move(display));
    if (!sinks) return Built::failure(sinks.error());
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
    const auto* declaration = graph.findNode(nodes.decoder);
    if (!declaration) return Built::failure(ErrorInfo::internalError("Display decoder declaration is missing"));
    auto created = MediaRuntimeNodeFactory::createVideoDecoder(
        *declaration, MediaPreparedLineageAllocation{references.value()});
    if (!created) return Built::failure(created.error());
    auto decoder = std::move(created).value();
    if (auto status = resolver->bindPreparedDecoder(std::move(source.decoder)); !status)
        return Built::failure(status.error());
    if (auto status = decoder->bindSourceReferenceAllocation(MediaPreparedLineageAllocation{references.value()}); !status)
        return Built::failure(status.error());
    result.sourceNodes.push_back(std::move(resolver));
    result.sourceNodes.push_back(std::move(decoder));
    if (source.video.filterActive) {
        auto filter = std::make_unique<VideoFilterNode>(nodes.frame.node);
        if (auto status = filter->bindSourceReferenceAllocation(MediaPreparedLineageAllocation{references.value()}); !status)
            return Built::failure(status.error());
        result.sourceNodes.push_back(std::move(filter));
    }
    result.executable.inputBindings.push_back({nodes.input, *source.ingress.kind(),
        std::move(source.ingress)});
    result.sinks = std::move(sinks).value();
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
    auto sinks = append(graph, source, endpoints.value().videoFormat, std::move(plan.display));
    if (!sinks) return Built::failure(sinks.error());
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
    result.sinks = std::move(sinks).value();
    result.threading = plan.threading;
    return Built::success(std::move(result));
}
} // namespace media::ffmpeg::graph
