#include "MediaPresentationGraphBuilder.h"
#include "MediaRealtimeInputGraphBuilder.h"
#include "internal/graph/planner/realtime/MediaGraphFrameCreditContractPlanner.h"
#include "internal/graph/planner/realtime/MediaGraphPayloadProducerRegistryCompiler.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"

namespace media::ffmpeg::graph {

Result<MediaPresentationGraph> MediaPresentationGraphBuilder::build(
    MediaPreparedRealtimeInput input, MediaPresentationPlan plan)
{
    using Built = Result<MediaPresentationGraph>;
    if (!input.captureFacts() || !plan.target ||
        plan.frameBytes != input.captureFacts()->videoImageBytes)
        return Built::failure(ErrorInfo::invalidArgument("unmatched prepared input and presentation plan"));
    MediaPresentationGraph result;
    auto& graph = result.executable.graph;
    auto endpoints = MediaRealtimeInputGraphBuilder::appendCapture(graph, "input",
        MediaCaptureInputPlan{plan.captureBuffers, false, std::nullopt});
    if (!endpoints) return Built::failure(endpoints.error());
    const auto& source = endpoints.value().videoFrame;
    const auto& format = endpoints.value().videoFormat;
    const auto sink = graph.addNode(MediaNodeKind::VideoPresentation, "output.display", "Video presentation");
    if (!sink.isValid() ||
        !graph.addInputPort(sink, "format", MediaStreamKind::Metadata, MediaEdgeKind::Metadata,
            MediaPayloadKind::FormatContext).isValid() ||
        !graph.addInputPort(sink, "frame", MediaStreamKind::Video, MediaEdgeKind::RawFrame,
            MediaPayloadKind::Frame).isValid() ||
        !graph.connect(format.node, format.port, sink, "format", "display.format", plan.formatEdge).isValid() ||
        !graph.connect(source.node, source.port, sink, "frame", "display.frame", plan.frameEdge).isValid())
        return Built::failure(ErrorInfo::internalError("cannot bind presentation edges"));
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
    result.sink = std::make_unique<VideoPresentationNode>(sink, std::move(plan.target));
    result.threading = plan.threading;
    return Built::success(std::move(result));
}
} // namespace media::ffmpeg::graph
