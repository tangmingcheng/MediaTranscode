#include "application/realtime/MediaRealtimeVideoRunController.h"
#include "internal/graph/builder/realtime/MediaPresentationGraphBuilder.h"
#include "application/realtime/MediaRealtimeRecoveryWait.h"
#include "application/realtime/MediaPresentationProgress.h"
#include "application/realtime/MediaRealtimeOutputRunController.h"
#include "application/realtime/MediaRealtimeFixedOutputLifecycle.h"
#include "application/realtime/MediaRealtimeCompositionPreparer.h"
#include "internal/graph/planner/realtime/MediaDatagramServiceScopePlanner.h"

#include "internal/graph/builder/realtime/MediaRealtimeRtpTranscodeGraphBuilder.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncRuntimePlan.h"
#include "internal/graph/planner/realtime/MediaRealtimeProtocolOutputPlan.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpTranscodePlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeVideoRuntimePlan.h"
#include "internal/graph/runtime/MediaGraphRuntime.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/lifecycle/MediaRealtimeProgressTracker.h"
#include "internal/graph/runtime/lifecycle/MediaRealtimeRuntimeCompletion.h"
#include "internal/graph/runtime/lifecycle/MediaContinuousOutputDrain.h"
#include "internal/graph/runtime/lifecycle/MediaOutputDrainMonitor.h"
#include "internal/graph/planner/realtime/MediaRealtimeBranchDrainPlanner.h"

#include <algorithm>
#include <exception>
#include <type_traits>
#include <utility>
#include <variant>

namespace media::ffmpeg::graph {
namespace {

class MediaGraphRuntimeReset final {
public:
    explicit MediaGraphRuntimeReset(MediaGraphRuntime& runtime) noexcept
        : m_runtime(runtime)
    {
    }

    MediaGraphRuntimeReset(const MediaGraphRuntimeReset&) = delete;
    MediaGraphRuntimeReset& operator=(const MediaGraphRuntimeReset&) = delete;

    ~MediaGraphRuntimeReset() noexcept
    {
        if (m_runtime.state() == MediaGraphRuntimeState::Empty) {
            return;
        }
        try {
            m_runtime.reset();
        } catch (...) {
            m_runtime.abort();
        }
    }

private:
    MediaGraphRuntime& m_runtime;
};

struct MediaRealtimeVideoWaitOutcome final {
    ::media::Status status;
    MediaRealtimeVideoRunEndReason endReason;
    std::optional<MediaGraphRuntimeReport> failureReport;
};

MediaRealtimeVideoRunOutcome failureOutcome(
    ::media::ErrorInfo error,
    MediaRealtimeVideoRunStage stage,
    MediaRealtimeVideoRunEndReason endReason =
        MediaRealtimeVideoRunEndReason::Failure)
{
    return {
        ::media::Status::failure(std::move(error)),
        stage,
        endReason,
        std::nullopt,
        std::nullopt
    };
}

bool sameError(
    const ::media::ErrorInfo& left,
    const ::media::ErrorInfo& right) noexcept
{
    return left.code == right.code &&
           left.nativeCode == right.nativeCode &&
           left.message == right.message;
}

MediaRealtimeVideoRunOutcome makeCompletedRunOutcome(
    const MediaRealtimeVideoWaitOutcome& waitOutcome,
    const MediaRealtimeRuntimeCompletionOutcome& completion,
    MediaRealtimeVideoRunEndReason completionFailureReason,
    const MediaGraphRuntimeReport& finalReport)
{
    if (!waitOutcome.status) {
        return {
            ::media::Status::failure(waitOutcome.status.error()),
            MediaRealtimeVideoRunStage::RuntimeProgress,
            waitOutcome.endReason,
            waitOutcome.failureReport,
            finalReport
        };
    }
    if (completion.status) {
        return {
            ::media::Status::success(),
            MediaRealtimeVideoRunStage::Completed,
            waitOutcome.endReason,
            waitOutcome.failureReport,
            finalReport
        };
    }

    return {
        ::media::Status::failure(completion.status.error()),
        MediaRealtimeVideoRunStage::RuntimeCompletion,
        completionFailureReason,
        waitOutcome.failureReport,
        finalReport
    };
}

MediaRealtimeVideoOutputDescription outputDescription(
    const MediaProjectMpegTsRuntimeOutputPlan& output)
{
    if (const auto* rtp = std::get_if<MediaMpegTsRtpOutputPlan>(
            &output.transport)) {
        return {
            MediaRealtimeVideoOutputDescriptionKind::SessionDescriptionProtocol,
            rtp->sdp().path
        };
    }
    return {};
}

template <typename Output>
MediaRealtimeVideoOutputDescription outputDescriptionFromPlan(
    const Output& output)
{
    if constexpr (std::is_same_v<
                      Output,
                      MediaVideoOnlySeparateRtpOutputRuntimePlan> ||
                  std::is_same_v<Output, MediaSeparateRtpOutputRuntimePlan>) {
        return {
            MediaRealtimeVideoOutputDescriptionKind::
                SessionDescriptionProtocol,
            output.sdp.path
        };
    } else if constexpr (std::is_same_v<Output, MediaRtspPublicationPlan> ||
                         std::is_same_v<Output, MediaScheduledRtspPublicationPlan>) {
        // RTSP clients obtain the session description from the publishing server.
        return {};
    } else {
        return outputDescription(output);
    }
}

MediaRealtimeVideoOutputDescription outputDescription(
    const MediaRealtimeVideoRuntimePlan& runtimePlan)
{
    return std::visit(
        [](const auto& output) {
            return outputDescriptionFromPlan(output);
        },
        runtimePlan.outputAdapter);
}

MediaRealtimeVideoOutputDescription outputDescription(
    const MediaRealtimeAvSyncRuntimePlan& runtimePlan)
{
    return std::visit(
        [](const auto& output) {
            return outputDescriptionFromPlan(output);
        },
        runtimePlan.protocolOutput);
}

MediaRealtimeVideoOutputDescription outputDescription(
    const MediaRealtimeRuntimePlan& runtimePlan)
{
    return std::visit(
        [](const auto& selectedRuntime) {
            return outputDescription(selectedRuntime);
        },
        runtimePlan);
}

MediaRealtimeVideoPreparedReport preparedReport(
    const MediaRealtimeRtpTranscodePlan& plan)
{
    const auto& selected = plan.videoPlan.selected;
    MediaRealtimeVideoPreparedReport report;
    report.inputType = plan.inputType;
    report.inputLayout = plan.inputLayout;
    report.outputLayout = plan.outputLayout;
    report.outputTransport = plan.outputTransport;
    report.streamSet = std::holds_alternative<MediaRealtimeVideoRuntimePlan>(plan.runtime)
        ? MediaTranscodeStreamSet::VideoOnly : MediaTranscodeStreamSet::AudioVideo;
    report.selectedChain = selected.label;
    report.selectedScore = selected.score;
    report.decoderName = selected.decoder.ffmpegName;
    report.filterActive = selected.filterActive;
    report.filterName = selected.filter.filterName;
    report.encoderName = selected.encoder.ffmpegName;
    report.outputCodecName = plan.videoPlan.outputCodecName;
    report.hardwareDeviceKind = selected.encoder.deviceKind();
    report.zeroCopyPlanned = selected.zeroCopy;
    report.outputDescription = outputDescription(plan.runtime);

    if (const auto* avRuntime = std::get_if<MediaRealtimeAvSyncRuntimePlan>(
            &plan.runtime)) {
        MediaRealtimeVideoPreparedAudioReport audio;
        audio.branchMode = avRuntime->audioPipeline.branchMode;
        audio.reason = avRuntime->audioPipeline.reason;
        if (avRuntime->audioPipeline.resolvedOutput) {
            const auto& resolved = *avRuntime->audioPipeline.resolvedOutput;
            audio.resolvedOutput = MediaRealtimeVideoPreparedAudioOutput {
                resolved.codecName(),
                resolved.sampleRate(),
                resolved.channels(),
                resolved.codecFrameSamples(),
                resolved.encoderName(),
                resolved.bitrateKbps()
            };
        }
        report.audio = std::move(audio);
    }
    return report;
}

::media::Status notifyPrepared(
    const MediaRealtimeVideoRunObserver& observer,
    const MediaRealtimeVideoPreparedReport& report)
{
    if (!observer.prepared) {
        return ::media::Status::success();
    }
    try {
        observer.prepared(report);
        return ::media::Status::success();
    } catch (const std::exception& error) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            std::string("realtime prepared observer failed: ") + error.what()));
    } catch (...) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "realtime prepared observer failed with an unknown exception"));
    }
}

::media::Status notifyProgress(
    const MediaRealtimeVideoRunObserver& observer,
    const MediaGraphRuntimeReport& report)
{
    if (!observer.progress) {
        return ::media::Status::success();
    }
    try {
        observer.progress(report);
        return ::media::Status::success();
    } catch (const std::exception& error) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            std::string("realtime progress observer failed: ") + error.what()));
    } catch (...) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "realtime progress observer failed with an unknown exception"));
    }
}

MediaRealtimeVideoWaitOutcome waitForRealtimeProgress(
    MediaGraphRuntime& runtime,
    const MediaRealtimeVideoRunPolicy& policy,
    MediaRealtimeVideoRunControl& control,
    const MediaRealtimeVideoRunObserver& observer,
    MediaRealtimeOutputRunController* outputs,
    MediaRealtimeFixedOutputLifecycle* fixedOutput, MediaPresentationProgress& displays)
{
    using Clock = std::chrono::steady_clock;
    const auto startedAt = Clock::now();
    auto lastProgressAt = startedAt;
    MediaRealtimeRecoveryWait recoveryWait;
    bool initialOutputRequired = true;
    MediaRealtimeProgressTracker progressTracker;
    const auto workerStartupGrace = std::min(
        policy.progressTimeout(),
        std::max(
            policy.pollInterval() * 2,
            std::chrono::milliseconds{1000}));

    while (true) {
        if (outputs) {
            auto changed = outputs->poll();
            if (!changed) return {::media::Status::failure(changed.error()), MediaRealtimeVideoRunEndReason::Failure};
        }
        displays.poll(runtime.diagnosticsEnabled());
        auto lifecycleStatus = runtime.synchronizeThreadedState();
        if (!lifecycleStatus) {
            return {
                ::media::Status::failure(lifecycleStatus.error()),
                MediaRealtimeVideoRunEndReason::WorkerFailure
            };
        }
        if (control.stopRequested()) {
            return {
                ::media::Status::success(),
                MediaRealtimeVideoRunEndReason::CallerStop
            };
        }
        if (fixedOutput) {
            auto ready = fixedOutput->poll(runtime);
            if (!ready) return {::media::Status::failure(ready.error()), MediaRealtimeVideoRunEndReason::Failure};
            if (control.stopRequested()) return {::media::Status::success(), MediaRealtimeVideoRunEndReason::CallerStop};
        }
        if (!runtime.threadedRunning()) {
            break;
        }
        if (runtime.threadedCompleted()) {
            return {
                ::media::Status::success(),
                MediaRealtimeVideoRunEndReason::SourceCompleted
            };
        }

        MediaGraphRuntimeReport progressReport = MediaGraphRuntimeReporter::capture(runtime);
        if (outputs) outputs->aggregate(progressReport);
        auto sampleStatus = runtime.acceptanceCollector().sample(
            progressReport.metrics.encodedPacketsPushed);
        if (!sampleStatus) {
            return {
                ::media::Status::failure(sampleStatus.error()),
                MediaRealtimeVideoRunEndReason::Failure
            };
        }
        MediaGraphRuntimeReport report = MediaGraphRuntimeReporter::capture(runtime);
        const auto sharedWorkerErrors = report.metrics.workerErrors;
        if (outputs) outputs->aggregate(report);
        auto observerStatus = notifyProgress(observer, report);
        if (!observerStatus) {
            return {
                ::media::Status::failure(observerStatus.error()),
                MediaRealtimeVideoRunEndReason::Failure
            };
        }

        if (sharedWorkerErrors > 0) {
            auto workerFailure = runtime.synchronizeThreadedState();
            if (!workerFailure) {
                return {
                    ::media::Status::failure(workerFailure.error()),
                    MediaRealtimeVideoRunEndReason::WorkerFailure
                };
            }
            return {
                ::media::Status::failure(::media::ErrorInfo::internalError(
                    "realtime runtime reported worker errors without a preserved primary failure")),
                MediaRealtimeVideoRunEndReason::WorkerFailure
            };
        }

        const auto now = Clock::now();
        if (report.metrics.activeWorkers == 0 &&
            now - startedAt >= workerStartupGrace) {
            auto terminalStatus = runtime.synchronizeThreadedState();
            if (!terminalStatus) {
                return {
                    ::media::Status::failure(terminalStatus.error()),
                    MediaRealtimeVideoRunEndReason::WorkerFailure
                };
            }
            if (runtime.threadedCompleted()) {
                return {
                    ::media::Status::success(),
                    MediaRealtimeVideoRunEndReason::SourceCompleted
                };
            }
            return {
                ::media::Status::failure(::media::ErrorInfo::notInitialized(
                    "realtime runtime has no active workers")),
                MediaRealtimeVideoRunEndReason::RuntimeStopped
            };
        }

        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                now - startedAt);
        auto progress = progressTracker.observe(
            report.metrics.workerProgress,
            report.metrics.encodedPacketsPushed,
            elapsed);
        if (!progress) {
            return {
                ::media::Status::failure(progress.error()),
                MediaRealtimeVideoRunEndReason::Failure
            };
        }
        if (progress.value()) {
            lastProgressAt = now;
        }

        const bool consumingWithoutOutputs = outputs && !outputs->hasOutputs();
        // A subsequent add has its own startup deadline measured from admission.
        if (consumingWithoutOutputs) initialOutputRequired = false;
        if (initialOutputRequired && progressTracker.firstOutputDeadlineExpired(
                elapsed, policy.firstOutputTimeout())) {
            return {
                ::media::Status::failure(::media::ErrorInfo::notInitialized(
                    "realtime runtime produced no encoded output before startup deadline")),
                MediaRealtimeVideoRunEndReason::FirstOutputTimeout
            };
        }
        if (policy.maximumDuration() &&
            progressTracker.maximumOutputDurationExpired(
                elapsed, *policy.maximumDuration())) {
            return {
                ::media::Status::success(),
                MediaRealtimeVideoRunEndReason::MaximumDuration
            };
        }
        recoveryWait.observe(report, now, startedAt, lastProgressAt, policy.progressTimeout(),
            consumingWithoutOutputs ? MediaRealtimeRecoveryWait::Output::Inactive
                                    : MediaRealtimeRecoveryWait::Output::Encoded);

        if (outputs ? outputs->waitForProgressOrStop(policy.pollInterval())
                    : control.waitForStop(policy.pollInterval())) {
            return {
                ::media::Status::success(),
                MediaRealtimeVideoRunEndReason::CallerStop
            };
        }
    }

    return {
        ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "realtime runtime stopped before progress condition completed")),
        MediaRealtimeVideoRunEndReason::RuntimeStopped
    };
}

} // namespace

MediaRealtimeVideoRunPolicy::MediaRealtimeVideoRunPolicy(
    std::chrono::milliseconds progressTimeout,
    std::chrono::milliseconds firstOutputTimeout,
    std::chrono::milliseconds pollInterval,
    std::optional<std::chrono::milliseconds> maximumDuration) noexcept
    : m_progressTimeout(progressTimeout),
      m_firstOutputTimeout(firstOutputTimeout),
      m_pollInterval(pollInterval),
      m_maximumDuration(maximumDuration)
{
}

::media::Result<MediaRealtimeVideoRunPolicy>
MediaRealtimeVideoRunPolicy::create(
    std::chrono::milliseconds progressTimeout,
    std::chrono::milliseconds firstOutputTimeout,
    std::chrono::milliseconds pollInterval,
    std::optional<std::chrono::milliseconds> maximumDuration)
{
    MediaRealtimeVideoRunPolicy policy(
        progressTimeout,
        firstOutputTimeout,
        pollInterval,
        maximumDuration);
    auto status = policy.validate();
    if (!status) {
        return ::media::Result<MediaRealtimeVideoRunPolicy>::failure(
            status.error());
    }
    return ::media::Result<MediaRealtimeVideoRunPolicy>::success(
        std::move(policy));
}

::media::Status MediaRealtimeVideoRunPolicy::validate() const
{
    if (m_progressTimeout.count() <= 0 ||
        m_firstOutputTimeout.count() <= 0 ||
        m_pollInterval.count() <= 0 ||
        (m_maximumDuration && m_maximumDuration->count() <= 0)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "configured runtime duration, progress timeout, first-output timeout, and poll interval must be positive"));
    }
    return ::media::Status::success();
}

std::chrono::milliseconds
MediaRealtimeVideoRunPolicy::progressTimeout() const noexcept
{
    return m_progressTimeout;
}

std::chrono::milliseconds
MediaRealtimeVideoRunPolicy::firstOutputTimeout() const noexcept
{
    return m_firstOutputTimeout;
}

std::chrono::milliseconds
MediaRealtimeVideoRunPolicy::pollInterval() const noexcept
{
    return m_pollInterval;
}

std::optional<std::chrono::milliseconds>
MediaRealtimeVideoRunPolicy::maximumDuration() const noexcept
{
    return m_maximumDuration;
}

void MediaRealtimeVideoRunControl::requestStop() noexcept
{
    {
        std::lock_guard lock(m_waitMutex);
        m_state.store(State::StopRequested, std::memory_order_release);
    }
    m_preparationStop.request_stop();
    m_waitCondition.notify_all();
}

bool MediaRealtimeVideoRunControl::stopRequested() const noexcept
{
    return m_state.load(std::memory_order_acquire) == State::StopRequested;
}

bool MediaRealtimeVideoRunControl::tryClaimRuntimeStart() noexcept
{
    State expected = State::Ready;
    return m_state.compare_exchange_strong(
        expected,
        State::RuntimeStartClaimed,
        std::memory_order_acq_rel,
        std::memory_order_acquire);
}

bool MediaRealtimeVideoRunControl::waitForStop(
    std::chrono::milliseconds timeout)
{
    std::unique_lock lock(m_waitMutex);
    return m_waitCondition.wait_for(
        lock,
        timeout,
        [this] { return stopRequested(); });
}

MediaRealtimeVideoRunStage
MediaRealtimeVideoRunControl::activeStage() const noexcept
{
    return m_activeStage.load(std::memory_order_acquire);
}

std::optional<MediaRealtimeVideoRunFailureSignal>
MediaRealtimeVideoRunControl::firstFailureSignal() const noexcept
{
    if (!m_hasFirstFailureSignal.load(std::memory_order_acquire)) {
        return std::nullopt;
    }
    return m_firstFailureSignal;
}

void MediaRealtimeVideoRunControl::beginRunTracking() noexcept
{
    m_hasFirstFailureSignal.store(false, std::memory_order_release);
    m_activeStage.store(
        MediaRealtimeVideoRunStage::PolicyValidation,
        std::memory_order_release);
}

void MediaRealtimeVideoRunControl::setActiveStage(
    MediaRealtimeVideoRunStage stage) noexcept
{
    m_activeStage.store(stage, std::memory_order_release);
}

void MediaRealtimeVideoRunControl::recordFirstFailureSignal(
    const ::media::ErrorInfo& error,
    MediaRealtimeVideoRunStage stage,
    MediaRealtimeVideoRunEndReason endReason) noexcept
{
    if (m_hasFirstFailureSignal.load(std::memory_order_acquire)) {
        return;
    }
    m_firstFailureSignal = {
        error.code, error.nativeCode, stage, endReason };
    m_hasFirstFailureSignal.store(true, std::memory_order_release);
}

MediaRealtimeVideoRunOutcome MediaRealtimeVideoRunController::run(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimeVideoRunPolicy& policy,
    MediaRealtimeVideoRunControl& control,
    const MediaRealtimeVideoRunObserver& observer)
{
    control.beginRunTracking();
    std::optional<MediaRealtimeFixedOutputLifecycle> fixedOutput;
    const auto execute = [&]() -> MediaRealtimeVideoRunOutcome {
    const auto enterStage = [&control](
        MediaRealtimeVideoRunStage stage) noexcept {
        control.setActiveStage(stage);
    };
    const auto returnFailure = [&control](
        const ::media::ErrorInfo& error,
        MediaRealtimeVideoRunStage stage,
        MediaRealtimeVideoRunEndReason endReason =
            MediaRealtimeVideoRunEndReason::Failure) {
        control.recordFirstFailureSignal(error, stage, endReason);
        return failureOutcome(error, stage, endReason);
    };
    try {
        MediaGraphRuntime runtime;
        MediaGraphRuntimeReset reset(runtime);

        auto policyStatus = policy.validate();
        if (!policyStatus) {
            return returnFailure(
                policyStatus.error(),
                MediaRealtimeVideoRunStage::PolicyValidation);
        }
        if (control.stopRequested()) {
            enterStage(MediaRealtimeVideoRunStage::StopRequested);
            return returnFailure(
                ::media::ErrorInfo::cancelled(
                    "realtime video run stop was requested before preflight"),
                MediaRealtimeVideoRunStage::StopRequested,
                MediaRealtimeVideoRunEndReason::CallerStop);
        }

        std::optional<MediaPresentationAttachment> display;
        if (!request.hdmiPortIds.empty() && !request.output.transport)
            return runPresentation(runtime, request, policy, control, observer);

        if (!request.hdmiPortIds.empty() && request.composition)
            return returnFailure(::media::ErrorInfo::unsupported("Shared display requires a single video source"),
                MediaRealtimeVideoRunStage::Preflight);
        bool rtspPublication = false;
        std::optional<MediaRealtimeVideoSessionFacts> sessionFacts;
        std::optional<MediaRealtimeInitialOutputProducts> initialProducts;
        MediaRealtimeVideoPreparedReport prepared;
        MediaThreadingPolicy threadingPolicy;
        std::optional<MediaRealtimeExecutableGraph> preparedExecutable;
        if (request.composition) {
            enterStage(MediaRealtimeVideoRunStage::Preflight);
            auto composition = MediaRealtimeCompositionPreparer::prepare(request, control);
            if (!composition) {
                const auto stage = control.stopRequested() ? MediaRealtimeVideoRunStage::StopRequested
                                                           : MediaRealtimeVideoRunStage::Preflight;
                enterStage(stage);
                return returnFailure(composition.error(), stage,
                    control.stopRequested() ? MediaRealtimeVideoRunEndReason::CallerStop
                                            : MediaRealtimeVideoRunEndReason::Failure);
            }
            enterStage(MediaRealtimeVideoRunStage::ExecutableGraphBuild);
            prepared = std::move(composition.value().report);
            threadingPolicy = composition.value().threading;
            preparedExecutable.emplace(std::move(composition.value().executable));
        } else {
            enterStage(MediaRealtimeVideoRunStage::Preflight);
            std::shared_ptr<MediaPreparedPresentationPorts> ports;
            if (!request.hdmiPortIds.empty()) {
                auto preparedPorts = MediaPresentationPlanner::preparePorts(request.hdmiPortIds);
                if (!preparedPorts) return returnFailure(preparedPorts.error(), MediaRealtimeVideoRunStage::Preflight);
                ports = std::move(preparedPorts).value();
            }
            auto preflightResult =
                MediaRealtimeRtpTranscodePlanner::preflight(request, control.stopToken());
            if (!preflightResult) {
                return returnFailure(
                    preflightResult.error(),
                    MediaRealtimeVideoRunStage::Preflight);
            }
            MediaRealtimeTranscodePreflight preflight =
                std::move(preflightResult).value();
            if (const auto* video = std::get_if<MediaRealtimeVideoRuntimePlan>(&preflight.plan.runtime);
                video && video->datagramTransport) {
                const auto& encode = video->datagramTransport->encode();
                auto serviceScope = MediaDatagramServiceScopePlanner::plan(*video->datagramTransport);
                if (!serviceScope) return returnFailure(serviceScope.error(), MediaRealtimeVideoRunStage::Preflight);
                sessionFacts.emplace(MediaRealtimeVideoSessionFacts{
                    static_cast<const MediaRealtimeRtpTranscodePlanCore&>(preflight.plan),
                    video->timing.sourceTimeBase, video->threadingPolicy, video->lineageEdgePolicies,
                    serviceScope.value()});
                initialProducts.emplace(MediaRealtimeInitialOutputProducts{
                    encode.wireTraffic.peakWireBytesPerSecond,
                    std::move(serviceScope).value(),
                    video->startup.maximumWait, video->scheduling.initialGeneration});
            }
            rtspPublication = preflight.plan.outputTransport == MediaOutputTransportKind::RtspPublish;
            prepared = preparedReport(preflight.plan);
            if (!rtspPublication && prepared.streamSet == MediaTranscodeStreamSet::VideoOnly) {
                auto initialOutput = control.registerInitialOutput(prepared.outputDescription.path);
                if (!initialOutput) return returnFailure(initialOutput.error(), MediaRealtimeVideoRunStage::Preflight);
                prepared.outputId = initialOutput.value();
            }
            threadingPolicy = std::visit(
                [](const auto& runtimePlan) {
                    return runtimePlan.threadingPolicy;
                },
                preflight.plan.runtime);
            if (control.stopRequested()) {
                enterStage(MediaRealtimeVideoRunStage::StopRequested);
                return returnFailure(
                    ::media::ErrorInfo::cancelled(
                        "realtime video run stop was requested after preflight"),
                    MediaRealtimeVideoRunStage::StopRequested,
                    MediaRealtimeVideoRunEndReason::CallerStop);
            }

            enterStage(MediaRealtimeVideoRunStage::ExecutableGraphBuild);
            if (ports) {
                auto branch = MediaPresentationPlanner::planShared(preflight.plan.videoPlan,
                    preflight.prepared ? preflight.prepared->captureFacts() : nullptr, prepared.streamSet, *ports);
                if (!branch) return returnFailure(branch.error(), MediaRealtimeVideoRunStage::ExecutableGraphBuild);
                display.emplace(MediaPresentationAttachment{std::move(branch).value(), {}});
            }
            auto executableResult =
                MediaRealtimeRtpTranscodeGraphBuilder::buildExecutable(
                    std::move(preflight), display ? &*display : nullptr);
            if (!executableResult) {
                return returnFailure(
                    executableResult.error(),
                    MediaRealtimeVideoRunStage::ExecutableGraphBuild);
            }
            preparedExecutable.emplace(std::move(executableResult).value());
            if (const auto* video = std::get_if<MediaRealtimeVideoRuntimeBinding>(&preparedExecutable->runtimeBinding)) {
                threadingPolicy = video->runtime.threadingPolicy;
                if (sessionFacts) sessionFacts->threadingPolicy = threadingPolicy;
            }

        }
        MediaRealtimeExecutableGraph executable = std::move(*preparedExecutable);
        std::optional<MediaRuntimeBranchDrainPlan> continuousDrainPlan;
        std::optional<MediaScheduledOutputDrainPlan> scheduledDrainPlan;
        if (request.composition || (!rtspPublication && prepared.streamSet == MediaTranscodeStreamSet::AudioVideo)) {
            auto silence = MediaRunningTime::checkedFromTicks(policy.progressTimeout().count(), 1, 1000);
            if (!silence) return returnFailure(silence.error(), MediaRealtimeVideoRunStage::PolicyValidation);
            if (request.composition) {
                auto drain = MediaRealtimeBranchDrainPlanner::plan(silence.value());
                if (!drain) return returnFailure(drain.error(), MediaRealtimeVideoRunStage::PolicyValidation);
                continuousDrainPlan = drain.value();
            } else {
                const auto* binding = std::get_if<MediaAvSyncRuntimeBinding>(&executable.runtimeBinding);
                if (!binding) return returnFailure(::media::ErrorInfo::notInitialized(
                    "Fixed datagram output lacks its synchronized runtime binding"),
                    MediaRealtimeVideoRunStage::ExecutableGraphBuild);
                auto drain = MediaRealtimeBranchDrainPlanner::planScheduled(silence.value(), executable.graph, *binding);
                if (!drain) return returnFailure(drain.error(), MediaRealtimeVideoRunStage::ExecutableGraphBuild);
                scheduledDrainPlan.emplace(std::move(drain).value());
            }
        }

        if (rtspPublication || request.composition || prepared.streamSet == MediaTranscodeStreamSet::AudioVideo) {
            fixedOutput.emplace(0, prepared.outputDescription.path, control, observer, rtspPublication);
            auto id = control.registerInitialOutput(prepared.outputDescription.path);
            if (!id) return returnFailure(id.error(), MediaRealtimeVideoRunStage::PreparedNotification);
            prepared.outputId = id.value();
            fixedOutput->bindIdentity(id.value());
        }

        enterStage(MediaRealtimeVideoRunStage::PreparedNotification);
        auto preparedStatus = notifyPrepared(observer, prepared);
        if (!preparedStatus) {
            return returnFailure(
                preparedStatus.error(),
                MediaRealtimeVideoRunStage::PreparedNotification);
        }
        if (control.stopRequested()) {
            enterStage(MediaRealtimeVideoRunStage::StopRequested);
            return returnFailure(
                ::media::ErrorInfo::cancelled(
                    "realtime video run stop was requested before runtime compile"),
                MediaRealtimeVideoRunStage::StopRequested,
                MediaRealtimeVideoRunEndReason::CallerStop);
        }

        enterStage(MediaRealtimeVideoRunStage::RuntimeCompile);
        runtime.setDiagnosticsEnabled(
            request.parameters.execution.diagnosticLogEnabled);
        runtime.setThreadingPolicy(threadingPolicy);
        auto compileStatus = runtime.compile(std::move(executable));
        if (!compileStatus) {
            return returnFailure(
                compileStatus.error(),
                MediaRealtimeVideoRunStage::RuntimeCompile);
        }
        if (control.stopRequested()) {
            enterStage(MediaRealtimeVideoRunStage::StopRequested);
            return returnFailure(
                ::media::ErrorInfo::cancelled(
                    "realtime video run stop was requested before runtime node registration"),
                MediaRealtimeVideoRunStage::StopRequested,
                MediaRealtimeVideoRunEndReason::CallerStop);
        }

        enterStage(MediaRealtimeVideoRunStage::RuntimeNodeRegistration);
        MediaPresentationProgress displays;
        if (display) {
            auto registered = displays.bind(runtime, std::move(display->sinks), request.hdmiPortIds);
            if (!registered) return returnFailure(registered.error(), MediaRealtimeVideoRunStage::RuntimeNodeRegistration);
        }
        auto registerStatus = runtime.registerDefaultRuntimeNodes();
        if (!registerStatus) {
            return returnFailure(
                registerStatus.error(),
                MediaRealtimeVideoRunStage::RuntimeNodeRegistration);
        }
        if (fixedOutput && !rtspPublication) {
            auto recovery = MediaRealtimeOutputRunController::bindFixedDatagramRecovery(runtime);
            if (!recovery) return returnFailure(recovery.error(), MediaRealtimeVideoRunStage::RuntimeNodeRegistration);
        }
        std::unique_ptr<MediaRealtimeOutputRunController> outputs;
        if (!fixedOutput && prepared.streamSet == MediaTranscodeStreamSet::VideoOnly) {
            if (!sessionFacts || !initialProducts) return returnFailure(
                ::media::ErrorInfo::notInitialized("video-only session has no typed video session facts"),
                MediaRealtimeVideoRunStage::RuntimeNodeRegistration);
            auto effectiveRequest = request;
            effectiveRequest.parameters.execution.streamSet = prepared.streamSet;
            auto created = MediaRealtimeOutputRunController::create(effectiveRequest, std::move(*sessionFacts),
                *initialProducts, runtime, control, observer, policy, prepared.outputId);
            if (!created) return returnFailure(created.error(), MediaRealtimeVideoRunStage::RuntimeNodeRegistration);
            outputs = std::move(created).value();
        }
        if (!control.tryClaimRuntimeStart()) {
            enterStage(MediaRealtimeVideoRunStage::StopRequested);
            return returnFailure(
                ::media::ErrorInfo::cancelled(
                    "realtime video run stop was requested before runtime start"),
                MediaRealtimeVideoRunStage::StopRequested,
                MediaRealtimeVideoRunEndReason::CallerStop);
        }

        enterStage(MediaRealtimeVideoRunStage::RuntimeStart);
        if (fixedOutput) {
            auto started = fixedOutput->start(runtime, policy.firstOutputTimeout());
            if (!started) return returnFailure(started.error(), MediaRealtimeVideoRunStage::RuntimeStart);
            if (control.stopRequested()) return returnFailure(
                ::media::ErrorInfo::cancelled("realtime video run stop was requested during output notification"),
                MediaRealtimeVideoRunStage::StopRequested, MediaRealtimeVideoRunEndReason::CallerStop);
        }
        if (outputs) {
            auto started = outputs->startInitial();
            if (!started) return returnFailure(started.error(), MediaRealtimeVideoRunStage::RuntimeStart);
        }
        auto startStatus = runtime.startThreaded();
        if (!startStatus) {
            return returnFailure(
                startStatus.error(),
                MediaRealtimeVideoRunStage::RuntimeStart);
        }

        enterStage(MediaRealtimeVideoRunStage::RuntimeProgress);
        const MediaRealtimeVideoWaitOutcome waitOutcome =
            waitForRealtimeProgress(runtime, policy, control, observer, outputs.get(),
                fixedOutput ? &*fixedOutput : nullptr, displays);
        if (!waitOutcome.status) {
            control.recordFirstFailureSignal(
                waitOutcome.status.error(),
                MediaRealtimeVideoRunStage::RuntimeProgress,
                waitOutcome.endReason);
        }
        enterStage(MediaRealtimeVideoRunStage::RuntimeCompletion);
        auto outputCompletion = outputs ? outputs->finish(waitOutcome.status) : ::media::Status::success();
        if (waitOutcome.status && outputCompletion && fixedOutput &&
            waitOutcome.endReason == MediaRealtimeVideoRunEndReason::CallerStop) {
            if (continuousDrainPlan && fixedOutput->running())
                outputCompletion = MediaContinuousOutputDrain::finish(runtime, *continuousDrainPlan, policy.pollInterval());
            else if (scheduledDrainPlan)
                outputCompletion = drainScheduledOutput(runtime, *scheduledDrainPlan, policy.pollInterval());
            // An owner records its error before publishing exit. A drain
            // observation (including a rejected request) can race that
            // publication. Resolve it before stop cancels other workers.
            if (const auto primary = runtime.threadedExecutor().primaryFailure())
                outputCompletion = ::media::Status::failure(primary->error);
        }
        const auto completion = MediaRealtimeRuntimeCompletion::complete(
            runtime, !waitOutcome.status ? waitOutcome.status : outputCompletion);
        auto completionFailureReason = MediaRealtimeVideoRunEndReason::Failure;
        if (!completion.status) {
            if (const auto primary = runtime.threadedExecutor().primaryFailure();
                primary && sameError(completion.status.error(), primary->error))
                completionFailureReason = MediaRealtimeVideoRunEndReason::WorkerFailure;
            control.recordFirstFailureSignal(
                completion.status.error(),
                MediaRealtimeVideoRunStage::RuntimeCompletion,
                completionFailureReason);
        }
        MediaGraphRuntimeReport finalReport = MediaGraphRuntimeReporter::capture(runtime);
        if (outputs) outputs->aggregate(finalReport);
        enterStage(MediaRealtimeVideoRunStage::Completed);
        return makeCompletedRunOutcome(
            waitOutcome,
            completion,
            completionFailureReason,
            finalReport);
    } catch (const std::bad_alloc&) {
        return failureOutcome(
            ::media::ErrorInfo::allocationFailed(
                "realtime video run stage allocation failed"),
            control.activeStage());
    } catch (const std::exception& error) {
        return failureOutcome(
            ::media::ErrorInfo::internalError(
                std::string("realtime video run stage failed: ") +
                error.what()),
            control.activeStage());
    } catch (...) {
        return failureOutcome(
            ::media::ErrorInfo::internalError(
                "realtime video run stage failed with an unknown exception"),
            control.activeStage());
    }
    };
    auto outcome = execute();
    if (!outcome.status) control.recordFirstFailureSignal(outcome.status.error(), outcome.stage, outcome.endReason);
    if (fixedOutput) {
        try {
        auto retired = fixedOutput->finish(outcome);
        if (!retired && outcome.status) return failureOutcome(retired.error(),
            MediaRealtimeVideoRunStage::RuntimeCompletion);
        } catch (const std::bad_alloc&) {
            if (outcome.status) return failureOutcome(::media::ErrorInfo::allocationFailed(
                "fixed output termination allocation failed"), MediaRealtimeVideoRunStage::RuntimeCompletion);
        } catch (...) {
            if (outcome.status) return failureOutcome(::media::ErrorInfo::internalError(
                "fixed output termination failed"), MediaRealtimeVideoRunStage::RuntimeCompletion);
        }
    }
    return outcome;
}

} // namespace media::ffmpeg::graph
