#include "application/realtime/MediaRealtimeVideoRunController.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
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
    if (request.composition || request.input.type != RealtimeInputType::Hdmi ||
        request.output.transport || request.parameters.execution.streamSet != MediaTranscodeStreamSet::VideoOnly)
        return failure(ErrorInfo::unsupported("HDMI presentation currently requires video-only capture without network outputs"));
    auto input = MediaPreparedRealtimeInput::openCapture(request.input.captureDeviceId);
    if (!input) return failure(input.error());
    const auto* facts = input.value().captureFacts();
    if (!facts) return failure(ErrorInfo::notInitialized("missing capture facts"));
    auto plan = MediaPresentationPlanner::planCapture(*facts, *request.hdmiPortId);
    if (!plan) return failure(plan.error());
    control.setActiveStage(Stage::ExecutableGraphBuild);
    auto built = MediaPresentationGraphBuilder::build(std::move(input).value(), std::move(plan).value());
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
        const auto count = sink->presented();
        sink->requestRefresh();
        const bool waiting = sink->waiting();
        if (waiting || count != frames) {
            lastProgress = now;
            frames = count;
        } else if (now - lastProgress >= (frames ? policy.progressTimeout() : policy.firstOutputTimeout())) {
            return failure(ErrorInfo::hardwareUnavailable("no completed display commit within the run policy"),
                frames ? End::ProgressTimeout : End::FirstOutputTimeout);
        }
        if (auto sample = runtime.acceptanceCollector().sample(count); !sample)
            return failure(sample.error());
        mediaGraphDiagnosticLog(runtime.diagnosticsEnabled(), MediaGraphDiagnosticPhase::RuntimeNode,
            "presentation completed_commits=" + std::to_string(count) +
                " waiting_device=" + std::to_string(waiting));
        if (observer.progress) observer.progress(MediaGraphRuntimeReporter::capture(runtime));
    }
    control.setActiveStage(Stage::RuntimeCompletion);
    if (auto status = runtime.stop(); !status) return failure(status.error());
    control.setActiveStage(Stage::Completed);
    return {Status::success(), Stage::Completed, reason, std::nullopt, MediaGraphRuntimeReporter::capture(runtime)};
}
} // namespace media::ffmpeg::graph
