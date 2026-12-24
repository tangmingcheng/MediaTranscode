#include "internal/graph/runtime/channel/MediaChannel.h"
#include "internal/graph/planner/realtime/MediaRealtimeRequestClassifier.h"
#include "application/realtime/MediaRealtimeVideoRunController.h"
#include "application/realtime/MediaRealtimeRecoveryWait.h"
#include "application/realtime/MediaPresentationProgress.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/planner/realtime/MediaPacketPresentationSource.h"
#include "internal/graph/builder/realtime/MediaPresentationGraphBuilder.h"

namespace media::ffmpeg::graph {

MediaRealtimeVideoRunOutcome MediaRealtimeVideoRunController::runPresentation(
    MediaGraphRuntime& runtime, const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimeVideoRunPolicy& policy, MediaRealtimeVideoRunControl& control,
    const MediaRealtimeVideoRunObserver& observer)
{
    using Stage = MediaRealtimeVideoRunStage;
    using End = MediaRealtimeVideoRunEndReason;
    auto failure = [&](const ErrorInfo& error, End reason = End::Failure) {
        return MediaRealtimeVideoRunOutcome{Status::failure(error), control.activeStage(), reason,
            std::nullopt, std::nullopt};
    };
    control.setActiveStage(Stage::Preflight);
    if (request.composition || request.output.transport ||
        request.parameters.execution.streamSet != MediaTranscodeStreamSet::VideoOnly)
        return failure(ErrorInfo::unsupported("Direct display requires a single video input without network outputs"));
    auto prepare = [&]() -> Result<MediaPresentationGraph> {
        using Built = Result<MediaPresentationGraph>;
        if (MediaRealtimeRequestClassifier::unreliablePacketBoundary(request)) {
            auto source = MediaPacketPresentationSource::prepare(request, control.stopToken());
            if (!source) return Built::failure(source.error());
            const auto& video = source.value().stream;
            auto display = MediaPresentationPlanner::planBranch(*request.hdmiPortId,
                video.width, video.height, source.value().surface.format, &source.value());
            if (!display) return Built::failure(display.error());
            control.setActiveStage(Stage::ExecutableGraphBuild);
            return MediaPresentationGraphBuilder::build(std::move(source).value(), std::move(display).value());
        }
        if (request.input.type != RealtimeInputType::Hdmi)
            return Built::failure(ErrorInfo::unsupported("Direct display currently supports HDMI, raw RTP or MPEG-TS/UDP input"));
        auto input = MediaPreparedRealtimeInput::openCapture(request.input.captureDeviceId);
        if (!input) return Built::failure(input.error());
        const auto* facts = input.value().captureFacts();
        if (!facts) return Built::failure(ErrorInfo::notInitialized("missing capture facts"));
        auto plan = MediaPresentationPlanner::planCapture(*facts, *request.hdmiPortId);
        if (!plan) return Built::failure(plan.error());
        control.setActiveStage(Stage::ExecutableGraphBuild);
        return MediaPresentationGraphBuilder::build(std::move(input).value(), std::move(plan).value());
    };
    auto built = prepare();
    if (!built) return failure(built.error());
    auto& graph = built.value();
    control.setActiveStage(Stage::RuntimeCompile);
    runtime.setDiagnosticsEnabled(request.parameters.execution.diagnosticLogEnabled);
    runtime.setThreadingPolicy(graph.threading);
    if (auto status = runtime.compile(std::move(graph.executable)); !status) return failure(status.error());
    control.setActiveStage(Stage::RuntimeNodeRegistration);
    for (auto& node : graph.sourceNodes) {
        if (auto status = runtime.registerRuntimeNode(std::move(node)); !status) return failure(status.error());
    }
    auto* sink = graph.sink.get();
    if (auto status = runtime.registerRuntimeNode(std::move(graph.sink)); !status) return failure(status.error());
    if (auto status = runtime.registerDefaultRuntimeNodes(); !status) return failure(status.error());
    control.setActiveStage(Stage::RuntimeStart);
    if (!control.tryClaimRuntimeStart())
        return failure(ErrorInfo::cancelled("stopped before display startup"), End::CallerStop);
    if (auto status = runtime.startThreaded(); !status) return failure(status.error());
    control.setActiveStage(Stage::RuntimeProgress);
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto lastProgress = start;
    MediaRealtimeRecoveryWait recoveryWait;
    const bool livePackets = MediaRealtimeRequestClassifier::unreliablePacketBoundary(request);
    std::uint64_t frames = 0;
    End reason = End::CallerStop;
    while (!control.waitForStop(policy.pollInterval())) {
        if (auto status = runtime.synchronizeThreadedState(); !status)
            return failure(status.error(), End::WorkerFailure);
        if (runtime.threadedCompleted()) {
            reason = End::SourceCompleted;
            break;
        }
        const auto now = Clock::now();
        if (policy.maximumDuration() && now - start >= *policy.maximumDuration()) {
            reason = End::MaximumDuration;
            break;
        }
        const auto [count, waiting] = MediaPresentationProgress::poll(*sink, runtime.diagnosticsEnabled());
        if (waiting || count != frames) {
            lastProgress = now;
            frames = count;
        } else if ((!frames || !livePackets) &&
            now - lastProgress >= (frames ? policy.progressTimeout() : policy.firstOutputTimeout())) {
            return failure(ErrorInfo::hardwareUnavailable("no completed display commit within the run policy"),
                frames ? End::ProgressTimeout : End::FirstOutputTimeout);
        }
        if (auto sample = runtime.acceptanceCollector().sample(count); !sample)
            return failure(sample.error());
        if ((livePackets && frames) || observer.progress) {
            const auto report = MediaGraphRuntimeReporter::capture(runtime);
            if (livePackets && frames)
                recoveryWait.observe(report, now, start, lastProgress, policy.progressTimeout(),
                    waiting ? MediaRealtimeRecoveryWait::Output::Inactive : MediaRealtimeRecoveryWait::Output::Display);
            if (observer.progress) observer.progress(report);
        }
    }
    control.setActiveStage(Stage::RuntimeCompletion);
    if (auto status = runtime.stop(); !status) return failure(status.error());
    if (runtime.diagnosticsEnabled()) {
        for (const auto* channel : runtime.context().channels().channels()) {
            if (!channel) continue;
            const auto& binding = channel->binding();
            if (binding.streamKind != MediaStreamKind::Video) continue;
            const auto& queue = channel->metrics().queue;
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                "presentation_edge edge=" + std::to_string(binding.edgeId.value) +
                " from=" + std::to_string(binding.from.nodeId.value) +
                " to=" + std::to_string(binding.to.nodeId.value) +
                " pushed=" + std::to_string(queue.pushed.load()) +
                " popped=" + std::to_string(queue.popped.load()) +
                " dropped=" + std::to_string(queue.dropped.load()));
        }
    }
    control.setActiveStage(Stage::Completed);
    return {Status::success(), Stage::Completed, reason, std::nullopt, MediaGraphRuntimeReporter::capture(runtime)};
}
} // namespace media::ffmpeg::graph
