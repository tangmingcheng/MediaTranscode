#include "MediaPreparedGenericInputPlanner.h"
#include "internal/graph/utils/MediaUrlUtils.h"
extern "C" {
#include <libavutil/pixdesc.h>
}
#include "internal/graph/builder/codec/CodecResolverDecoderContextBuilder.h"
#include "internal/graph/builder/codec/MediaVideoDecoderPlanOptionCodec.h"
#include "internal/graph/planner/capability/MediaDecoderOpaqueRetentionAdapter.h"
#include "internal/graph/planner/video/MediaVideoDisplayGridPlanner.h"
#include "internal/graph/planner/realtime/MediaDatagramServiceScopePlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpTranscodePlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeScheduledPacketizationPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeVideoParametersPlanner.h"
#include "internal/graph/nodes/input/MediaRawRtpStreamDescriptorFactory.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpCodecDescriptor.h"
#include "internal/graph/planner/realtime/MediaVideoSharedSourcePlanner.h"

#include "internal/graph/planner/realtime/MediaPreparedRtpIngressPlanner.h"
#include "internal/graph/planner/realtime/MediaPreparedRtpInputStoragePlanner.h"
#include "internal/graph/planner/realtime/MediaStandaloneRtpVideoSource.h"
#include "internal/graph/planner/realtime/MediaCaptureStartupRetentionPlanner.h"
#include "internal/graph/planner/realtime/MediaPreparedRtpStartupPlanner.h"
#include "internal/graph/planner/avsync/MediaAvSyncStartupPolicyPlanner.h"

#include "internal/graph/planner/MediaAudioPipelinePlanner.h"
#include "internal/graph/planner/MediaPipelineCapabilityScanner.h"
#include "internal/graph/planner/avsync/MediaAvSyncPlanner.h"
#include "internal/graph/planner/avsync/MediaAvOutputSynchronizationPlanner.h"
#include "internal/graph/planner/capability/MediaSelectedEncoderPacketLayoutResolver.h"
#include "internal/graph/planner/realtime/MediaRealtimeInputPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAudioPlannerOptionsResolver.h"
#include "internal/graph/planner/realtime/MediaRealtimeMediaCapacityPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeOutputPolicyPlanner.h"
#include "internal/graph/planner/realtime/MediaPreparedEmissionResolver.h"
#include "internal/graph/planner/realtime/MediaRealtimeDeploymentPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeGraphResourceLedgerPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncRuntimePlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeRuntimePlanValidator.h"
#include "internal/graph/planner/realtime/MediaRealtimeAvSyncComponentBoundsPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeEdgePolicyPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeRequestClassifier.h"
#include "internal/graph/planner/realtime/MediaRealtimeRequestValidator.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpInputPlanValidator.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpVideoSignalingResolver.h"
#include "internal/graph/planner/realtime/MediaRealtimeTsInputPlanValidator.h"
#include "internal/graph/planner/realtime/MediaRealtimeVideoRuntimePlanner.h"
#include "MediaRealtimeTsInputPlanner.h"
#include "internal/graph/utils/MediaCodecNameUtils.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"

#include <chrono>
#include <limits>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

::media::Result<MediaRational> singleFrameIntervalLimit(MediaRational frameRate)
{
    using Result = ::media::Result<MediaRational>;
    if (frameRate.num <= 0 || frameRate.den <= 0) {
        return Result::failure(::media::ErrorInfo::notInitialized(
            "Frame recovery requires authoritative source cadence"));
    }
    // The midpoint between one and two source periods is the last interval
    // attributable to one frame when quantizing to nearest (ties to one).
    const auto numerator = std::int64_t{3} * frameRate.den;
    const auto denominator = std::int64_t{2} * frameRate.num;
    const auto divisor = std::gcd(numerator, denominator);
    if (numerator / divisor > std::numeric_limits<int>::max() ||
        denominator / divisor > std::numeric_limits<int>::max()) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Frame recovery interval is not representable"));
    }
    return Result::success(MediaRational{static_cast<int>(numerator / divisor),
                                         static_cast<int>(denominator / divisor)});
}


::media::Result<MediaAvSyncPreparedDemuxTimestampFacts>
preparedDemuxTimestampFacts(
    const MediaRealtimeRtpTranscodePlanCore& plan,
    const MediaAudioPipelinePlan& audio,
    const MediaPreparedRealtimeInput* prepared)
{
    if (!prepared) {
        return ::media::Result<MediaAvSyncPreparedDemuxTimestampFacts>::failure(
            ::media::ErrorInfo::notInitialized(
                "URL A/V planning requires the prepared input snapshot"));
    }
    const auto* video =
        prepared->inputStreamSnapshot(plan.videoPlan.sourceStreamIndex);
    const auto* audioStream =
        prepared->inputStreamSnapshot(audio.sourceStreamIndex);
    const auto* genericPlan = prepared->genericPlan();
    const auto* genericEvidence = prepared->genericEvidence();
    const auto* genericStartup = prepared->genericStartup();
    if (!video || !audioStream || !genericPlan || !genericEvidence ||
        !genericStartup ||
        video->index < 0 ||
        audioStream->index < 0 || video->index == audioStream->index ||
        !video->time.timeBase.isKnown() ||
        video->time.timeBase.num <= 0 || video->time.timeBase.den <= 0 ||
        !audioStream->time.timeBase.isKnown() ||
        audioStream->time.timeBase.num <= 0 ||
        audioStream->time.timeBase.den <= 0) {
        return ::media::Result<MediaAvSyncPreparedDemuxTimestampFacts>::failure(
            ::media::ErrorInfo::notInitialized(
                "URL A/V planning requires explicit prepared stream time bases"));
    }
    return ::media::Result<MediaAvSyncPreparedDemuxTimestampFacts>::success(
        MediaAvSyncPreparedDemuxTimestampFacts{
            video->index, video->time.timeBase,
            audioStream->index, audioStream->time.timeBase,
            *genericPlan, *genericEvidence, *genericStartup});
}

::media::Result<MediaVideoTranscodeParameters> resolveRealtimeVideoParameters(
    const MediaRealtimeVideoTranscodeParameters& requested,
    const MediaInputVideoStreamInfo& inputInfo,
    const MediaRealtimeOutputConfig& output)
{
    auto parameters = MediaRealtimeVideoParametersPlanner::plan(requested, output);
    if (!parameters) return parameters;
    auto planned = std::move(parameters).value();
    if (!planned.gop || *planned.gop <= 0) {
        return ::media::Result<MediaVideoTranscodeParameters>::failure(
            ::media::ErrorInfo::notInitialized(
                "Realtime output GOP must be an explicit positive encoding request"));
    }
    if (!planned.bitrateKbps || *planned.bitrateKbps <= 0) {
        return ::media::Result<MediaVideoTranscodeParameters>::failure(
            ::media::ErrorInfo::notInitialized(
                "Realtime video target bitrate was not validated"));
    }
    if (!planned.frameRate.specified()) {
        if (!inputInfo.frameRate.isKnown()) {
            return ::media::Result<MediaVideoTranscodeParameters>::failure(
                ::media::ErrorInfo::notInitialized(
                    "Realtime output frame rate cannot inherit an unobserved input frame rate"));
        }
        planned.frameRate.numerator = inputInfo.frameRate.num;
        planned.frameRate.denominator = inputInfo.frameRate.den;
    }
    return ::media::Result<MediaVideoTranscodeParameters>::success(std::move(planned));
}

::media::Result<MediaPipelinePlannerOptions> planVideoPipelineOptions(
    const MediaRealtimeRtpTranscodeRequest& options,
    const std::string& outputUrl)
{
    const MediaRealtimeVideoTranscodeParameters& video = options.parameters.video;
    if (video.width.has_value() != video.height.has_value()) {
        return ::media::Result<MediaPipelinePlannerOptions>::failure(
            ::media::ErrorInfo::invalidArgument("Realtime RTP video width and height must be specified together"));
    }
    MediaPipelinePlannerOptions plannerOptions(false,
                                               video.resizeRequested(),
                                               true);
    // Every encoded RTP output may need an independent picture after branch pressure.
    plannerOptions.requiresIndependentIntraFrame = true;
    plannerOptions.outputPath = outputUrl;
    plannerOptions.outputCodecName = video.codecName;
    plannerOptions.targetWidth = video.width.value_or(0);
    plannerOptions.targetHeight = video.height.value_or(0);
    auto rateControl = MediaEncoderRateControlRequest::create(
        video.rateControl, video.bitrateKbps, video.minBitrateKbps,
        video.maxBitrateKbps);
    if (!rateControl) {
        return ::media::Result<MediaPipelinePlannerOptions>::failure(
            rateControl.error());
    }
    plannerOptions.encoderRateControl = std::move(rateControl).value();
    auto encoderParameters = MediaRealtimeVideoParametersPlanner::plan(video, options.output);
    if (!encoderParameters)
        return ::media::Result<MediaPipelinePlannerOptions>::failure(encoderParameters.error());
    plannerOptions.encoderOpenRequest = std::move(encoderParameters).value();
    if (video.frameRate.complete() && video.frameRate.numerator &&
        video.frameRate.denominator) {
        plannerOptions.targetFrameRate = MediaRational{
            *video.frameRate.numerator, *video.frameRate.denominator};
    }
    plannerOptions.diagnosticLogEnabled = options.parameters.execution.diagnosticLogEnabled;
    if (options.input.type == RealtimeInputType::Hdmi)
        return ::media::Result<MediaPipelinePlannerOptions>::success(std::move(plannerOptions));
    if (auto status = MediaRealtimeInputPlanner::applyNetworkOptions(options, plannerOptions); !status)
        return ::media::Result<MediaPipelinePlannerOptions>::failure(status.error());
    return ::media::Result<MediaPipelinePlannerOptions>::success(std::move(plannerOptions));
}

MediaThreadingPolicy planThreadingPolicy() noexcept
{
    MediaThreadingPolicy policy;
    policy.mode = MediaThreadingMode::PerNodeWorker;
    policy.priority = MediaThreadPriority::High;
    policy.collectWorkerMetrics = true;
    return policy;
}

::media::Result<MediaPipelinePlan> planRawRtpVideoPipeline(
    const MediaRealtimeRtpTranscodeRequest& request,
    MediaInputVideoStreamInfo input)
{
    auto outputUrls = MediaRealtimeOutputPolicyPlanner::planUrls(request);
    if (!outputUrls) {
        return ::media::Result<MediaPipelinePlan>::failure(outputUrls.error());
    }
    auto pipelineOptions = planVideoPipelineOptions(
        request, outputUrls.value().video);
    if (!pipelineOptions) {
        return ::media::Result<MediaPipelinePlan>::failure(
            pipelineOptions.error());
    }
    pipelineOptions.value().probeWidth = input.width;
    pipelineOptions.value().probeHeight = input.height;
    pipelineOptions.value().sourceFrameRate = input.frameRate;
    return MediaPipelinePlanner::planVideoTranscodeKnownInput(
        std::move(input), request.input.videoRtp.url,
        std::move(pipelineOptions).value());
}

::media::Status validatePreplannedRawRtpVideo(
    const MediaPipelinePlan& plan,
    const MediaInputVideoStreamInfo& input,
    const std::string& inputUrl,
    const std::string& outputUrl)
{
    if (!plan.enabled ||
        plan.sourceStreamIndex != input.streamIndex ||
        plan.inputCodecName != canonicalCodecName(input.codecName) ||
        plan.inputPath != inputUrl || plan.outputPath != outputUrl) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "preplanned raw RTP video pipeline conflicts with resolved input"));
    }
    return ::media::Status::success();
}

} // namespace

::media::Result<std::vector<MediaRealtimeVideoSurfaceFootprintFact>>
preparedVideoSurfaceFacts(
    const MediaPipelinePlan& plan,
    const MediaInputVideoStreamInfo& source,
    MediaRational outputFrameRate)
{
    using Result = ::media::Result<
        std::vector<MediaRealtimeVideoSurfaceFootprintFact>>;
    std::vector<MediaRealtimeVideoSurfaceFootprintFact> facts;
    const auto append = [&](
        const std::optional<MediaHardwareDescriptor>& descriptor,
        MediaRational productionRate,
        const char* authority) -> ::media::Status {
        if (!descriptor || !descriptor->size.isValid()) {
            return ::media::Status::failure(
                ::media::ErrorInfo::notInitialized(
                    std::string(authority) +
                    " lacks a prepared frame contract"));
        }
        const auto& format = descriptor->surfacePixelFormat.empty()
            ? descriptor->pixelFormat
            : descriptor->surfacePixelFormat;
        if (format.empty()) {
            return ::media::Status::failure(
                ::media::ErrorInfo::notInitialized(
                    std::string(authority) +
                    " lacks a prepared surface pixel format"));
        }
        try {
            facts.push_back({descriptor->size.width, descriptor->size.height,
                             format, productionRate, authority});
        } catch (const std::bad_alloc&) {
            return ::media::Status::failure(
                ::media::ErrorInfo::allocationFailed(
                    "prepared video surface footprint facts"));
        }
        return ::media::Status::success();
    };

    if (source.suppliedFrameFormat) {
        const auto* format = av_get_pix_fmt_name(source.suppliedSurfaceFormat.value_or(*source.suppliedFrameFormat));
        if (!format || source.width <= 0 || source.height <= 0 || !source.suppliedFrameBytes)
            return Result::failure(ErrorInfo::invalidArgument("capture surface lacks prepared format or geometry"));
        facts.push_back({source.width, source.height, format, source.frameRate,
                         "prepared-capture-frame-contract", source.suppliedFrameBytes});
    } else if (auto status = append(plan.selected.decoder.outputFrame, source.frameRate,
                   "selected-decoder-output-frame-contract"); !status) {
        return Result::failure(status.error());
    }
    if (plan.filterActive) {
        if (auto status = append(
                plan.selected.filter.inputFrame,
                outputFrameRate,
                "selected-filter-input-frame-contract");
            !status) {
            return Result::failure(status.error());
        }
        if (auto status = append(
                plan.selected.filter.outputFrame,
                outputFrameRate,
                "selected-filter-output-frame-contract");
            !status) {
            return Result::failure(status.error());
        }
    }
    if (auto status = append(
            plan.selected.encoder.inputFrame,
            outputFrameRate,
            "selected-encoder-input-frame-contract");
        !status) {
        return Result::failure(status.error());
    }
    return Result::success(std::move(facts));
}

static ::media::Result<MediaRealtimeRtpTranscodePlan> planOutputBranchImpl(
    const MediaRealtimeVideoOutputRequest& requestedOutput,
    const MediaRealtimeRtpTranscodeRequest& sessionRequest,
    const MediaRealtimeVideoSessionFacts& sessionPlan,
    const MediaInputVideoStreamInfo& source,
    std::uint64_t sourceGeneration,
    MediaHardwareCapabilityProbe* outputProbe,
    const MediaPipelinePlan* existing)
{
    using Result = ::media::Result<MediaRealtimeRtpTranscodePlan>;
    if (!sessionPlan.resourceLedger || !sessionPlan.sourceTimeBase.isKnown() || sourceGeneration == 0 ||
        !sessionPlan.preparedVideoSource.frameRate.isKnown() ||
        source.streamIndex != sessionPlan.preparedVideoSource.streamIndex ||
        source.width != sessionPlan.preparedVideoSource.width ||
        source.height != sessionPlan.preparedVideoSource.height ||
        source.frameRate != sessionPlan.preparedVideoSource.frameRate ||
        sessionRequest.parameters.execution.streamSet != MediaTranscodeStreamSet::VideoOnly) {
        return Result::failure(::media::ErrorInfo::unsupported(
            "dynamic video output requires a video-only running session"));
    }
    auto request = sessionRequest;
    request.output = requestedOutput.output;
    request.parameters.video = requestedOutput.video;
    if (auto status = MediaRealtimeRtpTranscodePlanner::validateRealtimeRequestNoIo(request); !status) {
        return Result::failure(status.error());
    }
    auto urls = MediaRealtimeOutputPolicyPlanner::planUrls(request);
    if (!urls) return Result::failure(urls.error());
    auto options = planVideoPipelineOptions(request, urls.value().video);
    if (!options) return Result::failure(options.error());
    if (existing) {
        auto matched = MediaRealtimeRtpTranscodePlanner::matchesEncodingRequest(
            requestedOutput, sessionRequest, source, *existing);
        if (!matched) return Result::failure(matched.error());
        if (!matched.value()) return Result::failure(::media::ErrorInfo::invalidArgument(
            "Existing encoding group differs from the complete normalized request"));
    }
    auto pipeline = existing
        ? ::media::Result<MediaPipelinePlan>::success(*existing)
        : MediaPipelinePlanner::planVideoOutputBranch(source, sessionPlan.videoPlan.inputPath,
            sessionPlan.videoPlan.selected.decoder, std::move(options).value(), *outputProbe);
    if (!pipeline) return Result::failure(pipeline.error());
    const auto& open = pipeline.value().selected.encoder.encoderOpenContract;
    if (!open) return Result::failure(::media::ErrorInfo::notInitialized(
        "dynamic output requires prepared encoder open readback"));
    const auto cadence = open->frameRate;
    auto emission = MediaPreparedEmissionResolver::resolve(pipeline.value(), cadence, nullptr);
    if (!emission) return Result::failure(emission.error());
    auto surfaces = preparedVideoSurfaceFacts(pipeline.value(), source, cadence);
    if (!surfaces) return Result::failure(surfaces.error());
    auto deploymentBase = MediaRealtimeDeploymentPlanner::planBase(request, emission.value());
    if (!deploymentBase) return Result::failure(deploymentBase.error());
    auto ledger = MediaRealtimeGraphResourceLedgerPlanner::plan(
        {deploymentBase.value().transportTiming.encodedReservationLead, deploymentBase.value().transportTiming.senderTransportLead,
               deploymentBase.value().latency.maximumResidence}, emission.value(), surfaces.value(),
        pipeline.value().selected.encoder.hardware());
    if (!ledger) return Result::failure(ledger.error());
    auto deployment = MediaRealtimeDeploymentPlanner::complete(std::move(deploymentBase).value());
    if (!deployment) return Result::failure(deployment.error());
    MediaRealtimeRtpTranscodePlanningDraft draft;
    draft.inputType = sessionPlan.inputType;
    draft.preparedVideoSource = sessionPlan.preparedVideoSource;
    draft.inputLayout = sessionPlan.inputLayout;
    draft.input = sessionPlan.input;
    draft.requiredPreparedInputKind = sessionPlan.requiredPreparedInputKind;
    draft.outputLayout = *request.output.streamLayout;
    draft.outputTransport = *request.output.transport;
    draft.videoPlan = std::move(pipeline).value();
    draft.videoPlan.sharedSource = sessionPlan.videoPlan.sharedSource;
    draft.videoPlan.encodedOutputFanout = MediaVideoOutputFanoutPlan{
        MediaVideoNoOutputPolicy::Consume, MediaVideoOutputOverflowPolicy::RecoverAtMediaBoundary};
    auto gap = singleFrameIntervalLimit(source.frameRate);
    if (!gap) return Result::failure(gap.error());
    draft.videoPlan.maximumFrameDuplicationGap = gap.value();
    auto parameters = resolveRealtimeVideoParameters(request.parameters.video, source, request.output);
    if (!parameters) return Result::failure(parameters.error());
    draft.videoParameters = std::move(parameters).value();
    draft.queues = ledger.value().queues;
    draft.edgePolicies = MediaRealtimeEdgePolicyPlanner::plan(draft.queues);
    draft.threadingPolicy = sessionPlan.threadingPolicy;
    draft.resourceLedger = std::move(ledger).value();
    draft.deployment = std::move(deployment).value();
    MediaRealtimeOutputPlanningDraft output;
    output.packetCopyNormalizationRequired = false;
    if (auto status = MediaRealtimeOutputPolicyPlanner::apply(request, urls.value(), draft, output); !status) {
        return Result::failure(status.error());
    }
    if (MediaRealtimeRequestClassifier::separateStreamsOutput(request)) {
        auto packetization = MediaRealtimeScheduledPacketizationPlanner::planVideo(
            draft.videoPlan.selected, output.videoOutput, 90'000, 96);
        if (!packetization) return Result::failure(packetization.error());
        output.videoOutput.scheduledPacketization = std::move(packetization).value();
    }
    auto runtime = MediaRealtimeVideoRuntimePlanner::plan(
        draft, std::move(output), request, sessionPlan.sourceTimeBase,
        cadence, emission.value(), std::nullopt, 0);
    if (!runtime) return Result::failure(runtime.error());
    if (!runtime.value().datagramTransport) return Result::failure(::media::ErrorInfo::unsupported(
        "Dynamic datagram output admission requires a datagram transport plan"));
    auto serviceScope = MediaDatagramServiceScopePlanner::plan(*runtime.value().datagramTransport);
    if (!serviceScope) return Result::failure(serviceScope.error());
    if (serviceScope.value() != sessionPlan.serviceScope) return Result::failure(
        ::media::ErrorInfo::unsupported("Output changes its prepared interface service contract"));
    runtime.value().scheduling.initialGeneration = sourceGeneration;
    return Result::success(MediaRealtimeRtpTranscodePlan(
        std::move(draft), MediaRealtimeRuntimePlan(std::move(runtime).value())));
}

::media::Result<bool> MediaRealtimeRtpTranscodePlanner::matchesEncodingRequest(
    const MediaRealtimeVideoOutputRequest& output,
    const MediaRealtimeRtpTranscodeRequest& sessionRequest,
    const MediaInputVideoStreamInfo& source,
    const MediaPipelinePlan& existing)
{
    using Result = ::media::Result<bool>;
    if (!existing.encodingRequest) return Result::failure(::media::ErrorInfo::notInitialized(
        "Encoding group lacks its pre-probe request witness"));
    auto request = sessionRequest;
    request.output = output.output;
    request.parameters.video = output.video;
    if (auto status = validateRealtimeRequestNoIo(request); !status) return Result::failure(status.error());
    auto urls = MediaRealtimeOutputPolicyPlanner::planUrls(request);
    if (!urls) return Result::failure(urls.error());
    auto options = planVideoPipelineOptions(request, urls.value().video);
    if (!options) return Result::failure(options.error());
    auto normalized = MediaPipelinePlanner::normalizeEncodingRequest(source, options.value(), existing.selected.encoder);
    // A request unsupported by this existing backend is not a witness match.
    // Fresh planning still validates it against every ranked candidate and
    // reports the authoritative failure if none can implement the request.
    if (!normalized) return Result::success(false);
    return Result::success(normalized.value() == *existing.encodingRequest);
}

::media::Result<MediaRealtimeRtpTranscodePlan> MediaRealtimeRtpTranscodePlanner::planOutputBranch(
    const MediaRealtimeVideoOutputRequest& output,
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimeVideoSessionFacts& session,
    const MediaInputVideoStreamInfo& source, std::uint64_t generation,
    MediaHardwareCapabilityProbe& probe)
{
    return planOutputBranchImpl(output, request, session, source, generation, &probe, nullptr);
}

::media::Result<MediaRealtimeRtpTranscodePlan> MediaRealtimeRtpTranscodePlanner::planOutputForEncodingGroup(
    const MediaRealtimeVideoOutputRequest& output,
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimeVideoSessionFacts& session,
    const MediaInputVideoStreamInfo& source, std::uint64_t generation,
    const MediaPipelinePlan& existing)
{
    return planOutputBranchImpl(output, request, session, source, generation, nullptr, &existing);
}

::media::Result<MediaRealtimeRtpTranscodePlan> MediaRealtimeRtpTranscodePlanner::plan(
    const MediaRealtimeRtpTranscodeRequest& options)
{
    if (!options.input.type || *options.input.type != RealtimeInputType::RtpPort) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            ::media::ErrorInfo::unsupported(
                "URL and MPEG-TS realtime input require preflight() to preserve the prepared input contract"));
    }
    return planWithInput(
        options, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, std::nullopt, nullptr,
        nullptr, nullptr);
}

::media::Result<MediaRealtimeRtpTranscodePlan> MediaRealtimeRtpTranscodePlanner::planWithInput(
    const MediaRealtimeRtpTranscodeRequest& requestedOptions,
    const MediaRealtimeInputStreamInfo* preparedInput,
    const MediaTsSelectedProgramPlan* selectedTsProgram,
    const MediaPreparedRealtimeInput* preparedResource,
    const MediaPreparedRealtimeInput* preparedAudioResource,
    const MediaRtpIngressPlan* preparedVideoIngress,
    const MediaRtpIngressPlan* preparedAudioIngress,
    std::optional<MediaPipelinePlan> preplannedVideo,
    const MediaDetectedRtpVideoSignaling* detectedVideoSignaling,
    const MediaRational* detectedVideoFrameRate, const MediaPreparationControl* control)
{
    if (auto status = validateRealtimeRequestNoIo(requestedOptions); !status) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(status.error());
    }
    MediaRealtimeRtpTranscodeRequest options = requestedOptions;
    if (preparedResource && preparedResource->kind() == MediaPreparedRealtimeInputKind::Capture) {
        const auto* facts = preparedResource->captureFacts();
        if (!facts || !preparedInput || preparedInput->hasAudio != facts->audio.has_value())
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::notInitialized("capture track selection requires consistent prepared audio presence"));
        if (!preparedInput->hasAudio)
            options.parameters.execution.streamSet = MediaTranscodeStreamSet::VideoOnly;
    }
    std::optional<MediaSize> rawRtpCodedSize;
    std::optional<MediaRational> rawRtpSampleAspectRatio;
    if (MediaRealtimeRequestClassifier::rawRtpInput(options)) {
        auto resolvedSignaling =
            MediaRealtimeRtpVideoSignalingResolver::resolve(
                options.input.videoRtp, detectedVideoSignaling);
        if (!resolvedSignaling) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                resolvedSignaling.error());
        }
        options.input.videoRtp.fmtp = resolvedSignaling.value().fmtp;
        rawRtpCodedSize = resolvedSignaling.value().codedSize;
        rawRtpSampleAspectRatio = resolvedSignaling.value().sampleAspectRatio;
    } else if (detectedVideoSignaling) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "detected RTP video signaling is valid only for raw RTP input"));
    }
    auto outputUrls = MediaRealtimeOutputPolicyPlanner::planUrls(options);
    if (!outputUrls) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(outputUrls.error());
    }

    auto pipelineOptionsResult = planVideoPipelineOptions(options, outputUrls.value().video);
    if (!pipelineOptionsResult) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(pipelineOptionsResult.error());
    }
    MediaPipelinePlannerOptions pipelineOptions = std::move(pipelineOptionsResult).value();
    if (rawRtpCodedSize) {
        pipelineOptions.probeWidth = rawRtpCodedSize->width;
        pipelineOptions.probeHeight = rawRtpCodedSize->height;
    }
    if (detectedVideoFrameRate) {
        if (!detectedVideoFrameRate->isKnown()) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "detected raw RTP video frame rate is invalid"));
        }
        pipelineOptions.sourceFrameRate = *detectedVideoFrameRate;
    }

    auto audioOptionsResult =
        MediaRealtimeAudioPlannerOptionsResolver::resolve(options);
    if (!audioOptionsResult) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(audioOptionsResult.error());
    }
    MediaAudioPipelinePlannerOptions audioOptions = std::move(audioOptionsResult).value();

    std::optional<MediaAvSyncPlan> plannedRawRtpAvSync;
    if (MediaRealtimeRequestClassifier::rawRtpInput(options) &&
        options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo) {
        auto rtpInput = MediaAvSyncPlanner::planRtpInputClock(
            options, MediaAvSourceLifecycleMode::FailSessionOnSourceLoss);
        if (!rtpInput) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                rtpInput.error());
        }
        plannedRawRtpAvSync.emplace();
        plannedRawRtpAvSync->members = MediaTranscodeStreamSet::AudioVideo;
        plannedRawRtpAvSync->sourceClockMode =
            MediaAvSyncSourceClockMode::RtpSenderReports;
        plannedRawRtpAvSync->rtpInput = std::move(rtpInput).value();
    }

    std::optional<MediaRealtimeRawInputPlan> rawInput;
    MediaPipelinePlan videoPlan;
    std::optional<MediaAudioPipelinePlan> audioPlan;
    MediaVideoTranscodeParameters videoParameters;
    if (MediaRealtimeRequestClassifier::rawRtpInput(options)) {
        auto raw = MediaRealtimeInputPlanner::planRawRtp(
            options,
            plannedRawRtpAvSync ? &*plannedRawRtpAvSync : nullptr);
        if (!raw) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(raw.error());
        rawInput.emplace(std::move(raw).value());
        rawInput->video.width = pipelineOptions.probeWidth;
        rawInput->video.height = pipelineOptions.probeHeight;
        rawInput->video.frameRate = pipelineOptions.sourceFrameRate;
        rawInput->video.sampleAspectRatio = *rawRtpSampleAspectRatio;

        if (options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo) {
            auto plannedAudio = MediaAudioPipelinePlanner::planKnownAudio(*rawInput->audio, audioOptions);
            if (!plannedAudio) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(plannedAudio.error());
            }
            audioPlan.emplace(std::move(plannedAudio).value());
        }

        auto plannedVideoParameters = resolveRealtimeVideoParameters(options.parameters.video, rawInput->video, options.output);
        if (!plannedVideoParameters) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(plannedVideoParameters.error());
        }
        videoParameters = std::move(plannedVideoParameters).value();
        if (preplannedVideo) {
            if (auto status = validatePreplannedRawRtpVideo(
                    *preplannedVideo, rawInput->video, rawInput->videoUrl,
                    outputUrls.value().video);
                !status) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    status.error());
            }
            videoPlan = std::move(*preplannedVideo);
        } else {
            auto plannedVideo = MediaPipelinePlanner::planVideoTranscodeKnownInput(
                rawInput->video,
                rawInput->videoUrl,
                std::move(pipelineOptions));
            if (!plannedVideo) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    plannedVideo.error());
            }
            videoPlan = std::move(plannedVideo).value();
        }
        videoPlan.synthesizeMissingTimestamps = true;
    } else {
        MediaRealtimeInputStreamInfo realtimeInput;
        if (preparedInput) {
            realtimeInput = *preparedInput;
        } else {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Realtime URL and MPEG-TS planning requires prepared input stream information"));
        }

        auto plannedVideo = MediaPipelinePlanner::planVideoTranscodeKnownInput(
            realtimeInput.video,
            options.input.type == RealtimeInputType::Hdmi ? options.input.captureDeviceId : options.input.url,
            std::move(pipelineOptions));
        if (!plannedVideo) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(plannedVideo.error());
        }
        videoPlan = std::move(plannedVideo).value();
        auto plannedVideoParameters = resolveRealtimeVideoParameters(options.parameters.video, realtimeInput.video, options.output);
        if (!plannedVideoParameters) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(plannedVideoParameters.error());
        }
        videoParameters = std::move(plannedVideoParameters).value();

        if (options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo) {
            if (!realtimeInput.hasAudio) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    ::media::ErrorInfo::invalidArgument("Realtime RTP audio was requested but input has no audio stream"));
            }
            auto plannedAudio = MediaAudioPipelinePlanner::planKnownAudio(realtimeInput.audio, audioOptions);
            if (!plannedAudio) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(plannedAudio.error());
            }
            audioPlan.emplace(std::move(plannedAudio).value());
        }
    }

    const bool measureIngress = !audioPlan && !options.hdmiPortIds.empty() &&
        videoPlan.branchMode == MediaBranchMode::TranscodeFrame &&
        rawInput.has_value();
    if (measureIngress && !control)
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            ErrorInfo::notInitialized("Display ingress requires decoder preparation"));
    if (control && (audioPlan || measureIngress) && MediaDecoderOpaqueRetentionAdapter::supportsDecoder(
            videoPlan.selected.decoder.ffmpegName, videoPlan.selected.decoder.hwaccelName)) {
        // Both products require the opened decoder's retention bound. Only
        // synchronized input also binds the picture to a playback timeline.
        videoPlan.selected.decoderLineagePropagation = MediaVideoLineagePropagation::CodecCopyOpaque;
        auto& decoder = videoPlan.selected.decoder;
        std::unique_ptr<FFmpegFormatContextBuffer> rawDescriptor;
        if (rawInput) {
            auto descriptor = MediaRawRtpStreamDescriptorFactory::create(rawInput->videoDepacketizer);
            if (!descriptor) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(descriptor.error());
            rawDescriptor = std::move(descriptor).value();
        }
        const auto* snapshot = rawDescriptor
            ? rawDescriptor->inputStreamSnapshot(videoPlan.sourceStreamIndex)
            : preparedResource ? preparedResource->inputStreamSnapshot(videoPlan.sourceStreamIndex) : nullptr;
        if (!snapshot) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            ::media::ErrorInfo::notInitialized("Video lineage requires a prepared stream snapshot"));
        auto parameters = snapshot->cloneCodecParameters();
        if (!parameters) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(parameters.error());
        auto decoderOptions = MediaVideoDecoderPlanOptionCodec::encode(decoder);
        if (!decoderOptions) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(decoderOptions.error());
        if (auto status = control->check("video lineage decoder preparation"); !status)
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(status.error());
        auto opened = CodecResolverDecoderContextBuilder::build({parameters.value().get(), snapshot->time,
            &decoderOptions.value(), nullptr, videoPlan.selected.decoderLineagePropagation, *control});
        if (!opened) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(opened.error());
        if (auto status = control->check("video lineage decoder preparation"); !status)
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(status.error());
        decoder.preparedOpaqueRetention = MediaDecoderOpaqueRetentionAdapter::readAfterOpen(
            *opened.value().context, decoder.hwaccelName);
        if (!decoder.preparedOpaqueRetention) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            ::media::ErrorInfo::unsupported("Decoder has no verified opaque retention contract"));
        if (measureIngress) videoPlan.presentationDecoderProduct = MediaVideoDecodeLineageProduct::Ingress;
    } else if (measureIngress) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            ErrorInfo::unsupported("Display ingress requires verified decoder opaque propagation"));
    }

    if (!rawInput && !preparedInput)
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            ErrorInfo::notInitialized("video resource planning requires prepared source facts"));
    const auto& sourceVideo = rawInput ? rawInput->video : preparedInput->video;
    const auto sourceFrameRate = sourceVideo.frameRate;
    MediaRational outputFrameRate = sourceFrameRate;
    if (videoParameters.frameRate.complete() &&
        videoParameters.frameRate.numerator &&
        videoParameters.frameRate.denominator) {
        outputFrameRate = MediaRational{
            *videoParameters.frameRate.numerator,
            *videoParameters.frameRate.denominator};
    }
    std::optional<MediaRunningTime> accessUnitPeriod;
    if (audioPlan && MediaRealtimeRequestClassifier::rawRtpInput(options)) {
        using Result = ::media::Result<MediaRealtimeRtpTranscodePlan>;
        if (videoPlan.branchMode != MediaBranchMode::TranscodeFrame ||
            videoPlan.selected.decoderLineagePropagation != MediaVideoLineagePropagation::CodecCopyOpaque ||
            !videoPlan.selected.decoder.preparedOpaqueRetention)
            return Result::failure(ErrorInfo::unsupported(
                "Synchronized RTP video needs exact decoder AU identity and verified retention"));
        if (!videoParameters.frameRate.complete() || outputFrameRate.num <= 0 || outputFrameRate.den <= 0 ||
            sourceFrameRate.num <= 0 || sourceFrameRate.den <= 0)
            return Result::failure(ErrorInfo::notInitialized(
                "RTP presentation requires planned source and target cadence"));
        // A reachable point is at most one source period plus the existing gap
        // allowance away. Never assign this spacing to a packet as its duration.
        constexpr std::int64_t SecondNs = 1'000'000'000;
        const auto periodNs = (SecondNs * sourceFrameRate.den + sourceFrameRate.num - 1) / sourceFrameRate.num;
        accessUnitPeriod = MediaRunningTime::fromNanoseconds(periodNs);
    }
    if (videoPlan.branchMode == MediaBranchMode::TranscodeFrame && (!audioPlan || accessUnitPeriod)) {
        auto gap = singleFrameIntervalLimit(sourceFrameRate);
        if (!gap) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(gap.error());
        videoPlan.maximumFrameDuplicationGap = gap.value();
    }
    auto emission = MediaPreparedEmissionResolver::resolve(
        videoPlan, outputFrameRate, audioPlan ? &*audioPlan : nullptr);
    auto videoSurfaces = preparedVideoSurfaceFacts(
        videoPlan, sourceVideo, outputFrameRate);
    if (!videoSurfaces) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            videoSurfaces.error());
    }
    using PlanResult = ::media::Result<MediaRealtimeRtpTranscodePlan>;
    if (!emission) return PlanResult::failure(emission.error());
    const bool publish = options.output.transport == MediaOutputTransportKind::RtspPublish;
    std::optional<MediaRealtimeDeploymentBasePlan> datagram;
    std::optional<MediaRealtimeGraphResidence> residence;
    auto cadence = MediaRunningTime::checkedFromTicks(1, sourceFrameRate.den, sourceFrameRate.num);
    if (!cadence) return PlanResult::failure(cadence.error());
    auto inputGap = cadence.value();
    if (audioPlan && preparedResource && preparedResource->captureFacts()) {
        const auto& pcm = preparedResource->captureFacts()->audio;
        if (!pcm) return PlanResult::failure(ErrorInfo::notInitialized("capture startup requires PCM period timing"));
        auto audioPeriod = MediaRunningTime::checkedFromTicks(pcm->periodSamples, 1, pcm->sampleRate);
        if (!audioPeriod) return PlanResult::failure(audioPeriod.error());
        inputGap = std::max(inputGap, audioPeriod.value());
    }
    if (publish) {
        const auto burstDuration = [](const auto& encoded) {
            return MediaCheckedArithmetic::ceilScale(encoded.maximumBurstPayloadBytes,
                1'000'000'000ULL, encoded.sustainedPayloadBytesPerSecond, "RTSP encoded burst duration");
        };
        auto videoBurst = burstDuration(emission.value().video);
        if (!videoBurst) return PlanResult::failure(videoBurst.error());
        auto burst = videoBurst.value();
        if (emission.value().audio) {
            auto audioBurst = burstDuration(*emission.value().audio);
            if (!audioBurst) return PlanResult::failure(audioBurst.error());
            burst = std::max(burst, audioBurst.value());
        }
        if (!burst || burst > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()))
            return PlanResult::failure(ErrorInfo::invalidArgument("RTSP burst duration is outside the graph clock range"));
        const auto packetResidence = options.deployment.maximumWireResidence.value_or(
            MediaRunningTime::fromNanoseconds(static_cast<std::int64_t>(burst)));
        residence = MediaRealtimeGraphResidence{packetResidence, cadence.value(), inputGap};
    } else {
        auto base = MediaRealtimeDeploymentPlanner::planBase(options, emission.value());
        if (!base) return PlanResult::failure(base.error());
        datagram.emplace(std::move(base).value());
        residence = MediaRealtimeGraphResidence{datagram->transportTiming.encodedReservationLead,
                     datagram->transportTiming.senderTransportLead, inputGap};
    }
    const auto publication = publish
        ? std::optional{MediaRtspPublicationPlan::interleavedTcp(
            options.output.url, residence->packetResidence.nanoseconds())}
        : std::nullopt;
    if (publication && !publication->valid())
        return PlanResult::failure(ErrorInfo::invalidArgument("Invalid RTSP recovery I/O budget or destination"));
    auto resourceLedger = MediaRealtimeGraphResourceLedgerPlanner::plan(*residence, emission.value(),
        videoSurfaces.value(), videoPlan.selected.encoder.hardware());
    if (!resourceLedger) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            resourceLedger.error());
    }
    std::optional<MediaPreparedInputPayloadEnvelope> preparedInputPayload;
    std::uint64_t preparedInputReservedStorageBytes = 0;
    std::string preparedInputReservedStorageAuthority;
    if (preparedResource && preparedResource->captureFacts()) {
        const auto& capture = *preparedResource->captureFacts();
        MediaPreparedInputPayloadEnvelope payload{
            MediaPreparedInputPayloadSource::CaptureFrame, 1,
            "capture-read-returns-one-owned-frame",
            {{MediaStreamKind::Video, capture.videoImageBytes, "negotiated-capture-image-bytes"}}};
        if (options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo) {
            if (!capture.audio)
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    ErrorInfo::notInitialized("capture A/V requires negotiated PCM geometry"));
            const auto& pcm = *capture.audio;
            const int bytes = av_samples_get_buffer_size(nullptr, pcm.channels, pcm.periodSamples, pcm.format, 0);
            if (bytes <= 0)
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    ErrorInfo::invalidArgument("capture PCM period has no representable buffer size"));
            payload.streams.push_back({MediaStreamKind::Audio, static_cast<std::uint64_t>(bytes),
                                       "negotiated-pcm-period-buffer-bytes"});
        }
        preparedInputPayload.emplace(std::move(payload));
    } else if (preparedResource && preparedResource->genericPlan()) {
        const auto& generic = *preparedResource->genericPlan();
        preparedInputPayload.emplace(MediaPreparedGenericInputPlanner::videoPayload(
            generic.maximumVideoPacketBytes, "prepared-generic-input-maximum-video-packet"));
        preparedInputPayload->streams.push_back({MediaStreamKind::Audio,
            generic.maximumAudioPacketBytes, "prepared-generic-input-maximum-audio-packet"});
    } else if (preparedResource && preparedResource->kind() == MediaPreparedRealtimeInputKind::Generic &&
               options.parameters.execution.streamSet == MediaTranscodeStreamSet::VideoOnly) {
        auto capacity = MediaRealtimeMediaCapacityPlanner::plan(resourceLedger.value());
        if (!capacity) return PlanResult::failure(capacity.error());
        preparedInputPayload.emplace(MediaPreparedGenericInputPlanner::videoPayload(
            capacity.value().videoUnitBytes, "admitted-video-unit-bytes"));
    } else if (rawInput) {
        auto storage = MediaPreparedRtpInputStoragePlanner::plan(
            *rawInput, preparedVideoIngress, preparedAudioIngress, preparedResource, preparedAudioResource);
        if (!storage) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(storage.error());
        preparedInputPayload = std::move(storage.value().payload);
        preparedInputReservedStorageBytes = storage.value().reservedBytes;
        preparedInputReservedStorageAuthority = std::move(storage.value().authority);
        resourceLedger.value().rawRtpPreparationStorage = std::move(storage.value().preparation);
    }
    if (preparedInputPayload) {
        auto admitted = MediaRealtimeGraphResourceLedgerPlanner::
            admitPreparedInput(
                std::move(resourceLedger).value(),
                std::move(*preparedInputPayload),
                preparedInputReservedStorageBytes,
                std::move(preparedInputReservedStorageAuthority));
        if (!admitted) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                admitted.error());
        }
        resourceLedger = std::move(admitted);
    }
    if (preparedResource && preparedResource->captureFacts() &&
        options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo) {
        auto retention = planCaptureStartupRetention(*preparedResource->captureFacts(),
            *resourceLedger.value().preparedInputPayload);
        if (!retention) return PlanResult::failure(retention.error());
        auto admitted = MediaRealtimeGraphResourceLedgerPlanner::admitInputRetention(
            std::move(resourceLedger).value(), std::move(retention).value());
        if (!admitted) return PlanResult::failure(admitted.error());
        resourceLedger = std::move(admitted);
    }
    if (rawInput && options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo) {
        if (!preparedResource || !preparedAudioResource) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "RTP A/V startup requires sealed prepared inputs"));
        }
        auto startup = MediaAvSyncStartupPolicyPlanner::planInputPreflight(options);
        if (!startup) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(startup.error());
        if (!startup.value().maximumWaitNs) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::notInitialized("input startup acquisition window is missing"));
        }
        auto retention = MediaPreparedRtpStartupPlanner::plan(
            *rawInput, *preparedResource, preparedAudioResource,
            *startup.value().maximumWaitNs);
        if (!retention) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(retention.error());
        auto admitted = MediaRealtimeGraphResourceLedgerPlanner::admitInputRetention(
            std::move(resourceLedger).value(), std::move(retention).value());
        if (!admitted) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(admitted.error());
        resourceLedger = std::move(admitted);
    }
    MediaRealtimeRtpTranscodePlanningDraft plan;
    if (datagram) {
        auto deployment = MediaRealtimeDeploymentPlanner::complete(std::move(*datagram));
        if (!deployment) return PlanResult::failure(deployment.error());
        plan.deployment = std::move(deployment).value();
    }
    plan.inputType = *options.input.type;
    plan.inputLayout = MediaRealtimeRequestClassifier::rawRtpInput(options)
        ? RealtimeInputStreamLayout::SeparateStreams
        : MediaRealtimeRequestClassifier::mpegTsUdpInput(options)
            ? RealtimeInputStreamLayout::MuxedTransportStream
            : RealtimeInputStreamLayout::SessionDescribed;
    plan.outputLayout = *options.output.streamLayout;
    plan.outputTransport = *options.output.transport;
    plan.videoPlan = std::move(videoPlan);
    plan.presentationCount = options.hdmiPortIds.size();
    if (rawInput) plan.preparedVideoSource = rawInput->video;
    else if (preparedInput) plan.preparedVideoSource = preparedInput->video;
    else return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
        ::media::ErrorInfo::notInitialized("realtime video plan lacks its prepared source facts"));
    // Both A/V and video-only graphs share one isolated hardware source.
    // Static sinks need the same allocation evidence as dynamic distributors.
    const bool dynamicVideo = options.parameters.execution.streamSet == MediaTranscodeStreamSet::VideoOnly && !publish;
    if (plan.videoPlan.branchMode == MediaBranchMode::TranscodeFrame &&
        (dynamicVideo || !options.hdmiPortIds.empty())) {
        auto shared = MediaVideoSharedSourcePlanner::plan(plan.videoPlan, plan.preparedVideoSource,
            accessUnitPeriod ? MediaVideoFrameLineageProduct::SourceDisplayPoint
                             : MediaVideoFrameLineageProduct::CanonicalInterval);
        if (!shared) return PlanResult::failure(shared.error());
        plan.videoPlan.sharedSource = std::move(shared).value();
    }
    plan.audioPlan = std::move(audioPlan);
    plan.videoParameters = std::move(videoParameters);
    plan.queues = resourceLedger.value().queues;
    plan.resourceLedger = std::move(resourceLedger).value();
    plan.edgePolicies = MediaRealtimeEdgePolicyPlanner::plan(plan.queues);
    plan.threadingPolicy = planThreadingPolicy();
    if (MediaRealtimeRequestClassifier::realtimeUrlInput(options)) {
        plan.requiredPreparedInputKind = MediaPreparedRealtimeInputKind::Generic;
    } else if (MediaRealtimeRequestClassifier::mpegTsUdpInput(options)) {
        plan.requiredPreparedInputKind = MediaPreparedRealtimeInputKind::MpegTs;
    } else if (options.input.type == RealtimeInputType::Hdmi) {
        if (!preparedResource || !preparedResource->captureFacts() || !plan.queues.frame ||
            plan.queues.frame > std::numeric_limits<int>::max())
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ErrorInfo::invalidArgument("HDMI requires a prepared device and a bounded frame queue"));
        plan.requiredPreparedInputKind = MediaPreparedRealtimeInputKind::Capture;
        std::optional<int> audioBlockSamples;
        if (plan.audioPlan) {
            const auto& audio = preparedResource->captureFacts()->audio;
            if (!audio || audio->periodSamples <= 0)
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    ErrorInfo::invalidArgument("capture audio requires a negotiated positive block limit"));
            audioBlockSamples = audio->periodSamples;
        }
        const auto& envelope = plan.resourceLedger->preparedInputPayload;
        if (!envelope || envelope->source != MediaPreparedInputPayloadSource::CaptureFrame ||
            envelope->maximumPayloadsPerInputCompletion > std::numeric_limits<int>::max())
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ErrorInfo::invalidArgument("capture pool requires a bounded input completion"));
        const auto receiverSlots = preparedResource->captureFacts()->deviceResidentVideoBuffers;
        // The rate converter retains the previous input AVFrame across process calls.
        // Its AVBufferRef keeps a capture slot leased independently of the frame queue.
        const std::uint32_t cadenceHistorySlots = plan.videoParameters.frameRate.numerator && plan.videoParameters.frameRate.denominator ? 1U : 0U;
        const bool independent = preparedResource->captureFacts()->hardwareSurfaceFormat.has_value();
        const bool copyVideoToGraph = !independent && plan.resourceLedger->inputRetention &&
            plan.resourceLedger->inputRetention->video.maximumUnits > 0;
        // While a completion is copied into graph storage its device lease is
        // still live. The next completed batch needs independent slots until
        // the input worker can dequeue it, in addition to the rotating DMA set.
        const auto downstreamLeases = (independent || copyVideoToGraph) ? envelope->maximumPayloadsPerInputCompletion :
            static_cast<std::uint64_t>(plan.queues.frame) + cadenceHistorySlots;
        const auto bufferCount = downstreamLeases + receiverSlots + envelope->maximumPayloadsPerInputCompletion;
        if (bufferCount > std::numeric_limits<int>::max())
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ErrorInfo::invalidArgument("capture device and downstream buffer count exceeds graph capacity"));
        plan.capture = MediaCaptureInputPlan{static_cast<std::uint32_t>(bufferCount), copyVideoToGraph, audioBlockSamples};
    } else if (preparedResource) {
        const auto preparedKind = preparedResource->kind();
        if (!preparedKind || *preparedKind != MediaPreparedRealtimeInputKind::RawRtp) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "raw RTP automatic signaling requires prepared raw RTP input"));
        }
        plan.requiredPreparedInputKind = *preparedKind;
    }
    if (preparedAudioResource &&
        (!preparedAudioResource->kind() ||
         *preparedAudioResource->kind() !=
             MediaPreparedRealtimeInputKind::RawRtp)) {
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "raw RTP automatic signaling requires prepared raw RTP audio input"));
    }
    // A live RTSP subscription can start mid-GOP even over reliable TCP.
    // Synchronized A/V already admits its first video packet through the startup window.
    const bool rtspVideoOnly =
        options.parameters.execution.streamSet == MediaTranscodeStreamSet::VideoOnly &&
        MediaRealtimeRequestClassifier::realtimeUrlInput(options) && isRtspUrl(options.input.url);
    plan.videoInputStartRequiresKeyFrame =
        rtspVideoOnly || MediaRealtimeRequestClassifier::unreliablePacketBoundary(options);
    MediaRealtimeInputPlanner::applyNodePlans(options, rawInput ? &*rawInput : nullptr, plan);
    if (plan.requiredPreparedInputKind == MediaPreparedRealtimeInputKind::Generic &&
        options.parameters.execution.streamSet == MediaTranscodeStreamSet::VideoOnly)
        plan.input.selectedDemuxVideoStream = plan.videoPlan.sourceStreamIndex;
    if (MediaRealtimeRequestClassifier::rawRtpInput(options)) {
        plan.input.requiresPreparedInput =
            plan.requiredPreparedInputKind == MediaPreparedRealtimeInputKind::RawRtp;
        if (options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo)
            plan.input.rtpPacketDelivery = MediaRtpPacketDelivery::ClockBinder;
        else if (*plan.input.requiresPreparedInput && plan.videoPlan.branchMode == MediaBranchMode::TranscodeFrame) {
            if (auto status = MediaRealtimeInputPlanner::planRtpDecoderDelivery(plan.input, sourceFrameRate); !status)
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(status.error());
        } else
            plan.input.rtpPacketDelivery = MediaRtpPacketDelivery::ReceiverTimed;
        if (preparedVideoIngress) {
            if (!plan.input.rtpTransport || !preparedResource) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    ::media::ErrorInfo::notInitialized(
                        "planner-bound RTP ingress requires its prepared video transport"));
            }
            if (auto status = MediaPreparedRtpIngressPlanner::bind(
                    *preparedVideoIngress, *plan.input.rtpTransport); !status) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(status.error());
            }
        }
        if (plan.isolatedAudioInput) {
            if (*plan.input.requiresPreparedInput &&
                !preparedAudioResource) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    ::media::ErrorInfo::notInitialized(
                        "raw RTP automatic signaling requires synchronized prepared audio input"));
            }
            plan.isolatedAudioInput->rtpPacketDelivery = MediaRtpPacketDelivery::ClockBinder;
            plan.isolatedAudioInput->requiresPreparedInput =
                *plan.input.requiresPreparedInput;
            if (preparedAudioResource) {
                if (!preparedAudioIngress || !plan.isolatedAudioInput->rtpTransport) {
                    return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                        ::media::ErrorInfo::notInitialized(
                            "prepared RTP audio requires its own planned ingress product"));
                }
                if (auto status = MediaPreparedRtpIngressPlanner::bind(
                        *preparedAudioIngress, *plan.isolatedAudioInput->rtpTransport);
                    !status) {
                    return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(status.error());
                }
            }
        } else if (preparedAudioResource) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "raw RTP video-only plan rejects prepared audio input"));
        }
    }
    if (MediaRealtimeRequestClassifier::mpegTsUdpInput(options)) {
        if (!selectedTsProgram) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "MPEG-TS planning requires a selected program"));
        }
        if (!plan.resourceLedger) return PlanResult::failure(
            ErrorInfo::notInitialized("MPEG-TS retention requires the graph resource ledger"));
        auto pesCapacity = MediaRealtimeMediaCapacityPlanner::plan(*plan.resourceLedger);
        if (!pesCapacity) return PlanResult::failure(pesCapacity.error());
        auto ts = MediaRealtimeTsInputPlanner::plan(options, *selectedTsProgram,
            pesCapacity.value().videoUnitBytes, pesCapacity.value().audioUnitBytes);
        if (!ts) return PlanResult::failure(ts.error());
        auto admitted = MediaRealtimeGraphResourceLedgerPlanner::admitPreparedInput(
            std::move(*plan.resourceLedger), std::move(ts.value().payload), 0, {});
        if (!admitted) return PlanResult::failure(admitted.error());
        admitted = MediaRealtimeGraphResourceLedgerPlanner::admitInputRetention(
            std::move(admitted).value(), std::move(ts.value().retention));
        if (!admitted) return PlanResult::failure(admitted.error());
        plan.resourceLedger = std::move(admitted).value();
        plan.input.mpegTs = std::move(ts.value().demux);
    }
    MediaRealtimeOutputPlanningDraft output;
    output.packetCopyNormalizationRequired =
        *options.input.type != RealtimeInputType::RtpPort;
    if (!publish) {
        auto status = MediaRealtimeOutputPolicyPlanner::apply(options, outputUrls.value(), plan, output);
        if (!status) return PlanResult::failure(status.error());
    }
    std::optional<MediaProjectMpegTsResolvedPipelineFacts> resolvedTsFacts;
    if (MediaRealtimeRequestClassifier::muxedTransportOutput(options) &&
        options.parameters.execution.streamSet ==
            MediaTranscodeStreamSet::AudioVideo) {
        if (!plan.audioPlan || !plan.audioPlan->resolvedOutput) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "Project MPEG-TS output requires resolved audio format facts"));
        }
        auto videoPacketLayout =
            MediaSelectedEncoderPacketLayoutResolver::resolve(plan.videoPlan);
        if (!videoPacketLayout) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                videoPacketLayout.error());
        }
        resolvedTsFacts.emplace(MediaProjectMpegTsResolvedPipelineFacts{
            plan.videoPlan.outputCodecName,
            std::move(videoPacketLayout).value(),
            *plan.audioPlan->resolvedOutput});
    }
    if (options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo) {
        if (!plan.audioPlan) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "AudioVideo planning requires an audio pipeline product"));
        }
        const MediaAudioPipelinePlan& plannedAudio = *plan.audioPlan;
        std::optional<MediaAvSyncPreparedDemuxTimestampFacts> demuxFacts;
        if (MediaRealtimeRequestClassifier::realtimeUrlInput(options)) {
            auto preparedFacts =
                preparedDemuxTimestampFacts(
                    plan, plannedAudio, preparedResource);
            if (!preparedFacts) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    preparedFacts.error());
            }
            demuxFacts = std::move(preparedFacts).value();
        }
        if (!plannedAudio.resolvedOutput) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "A/V synchronization requires resolved output audio facts"));
        }
        const auto* selectedAudioVideoProgram = selectedTsProgram
            ? std::get_if<MediaTsAudioVideoSelectedProgramPlan>(
                  selectedTsProgram)
            : nullptr;
        const MediaAvOutputTimingFacts outputTiming = publish
            ? MediaAvOutputTimingFacts{MediaAvRtspSynchronizationFacts{
                *publication, residence->packetResidence}}
            : MediaAvOutputTimingFacts{std::cref(*plan.deployment)};
        auto outputSynchronization = MediaAvOutputSynchronizationPlanner::plan(
            {options.mediaId, options.output.streamLayout, options.output.transport,
             options.parameters.video.frameRate, plannedAudio.resolvedOutput->sampleRate(),
             outputTiming, resolvedTsFacts ? &*resolvedTsFacts : nullptr});
        if (!outputSynchronization) return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
            outputSynchronization.error());
        std::optional<MediaAvSyncCaptureClockPlan> captureClock;
        if (preparedResource && preparedResource->captureFacts()) {
            const auto& capture = *preparedResource->captureFacts();
            if (!capture.audio) return PlanResult::failure(ErrorInfo::notInitialized("missing capture PCM clock"));
            const auto audioBase = capture.audio->timestampTimeBase();
            captureClock = MediaAvSyncCaptureClockPlan{
                {capture.timestampTimeBase.num, capture.timestampTimeBase.den}, {audioBase.num, audioBase.den}};
        }
        auto avSync = MediaAvSyncPlanner::plan(
            options, selectedAudioVideoProgram, outputSynchronization.value(),
            demuxFacts ? &*demuxFacts : nullptr, captureClock,
            *plan.resourceLedger, accessUnitPeriod,
            plannedAudio.branchMode,
            plannedAudio.resolvedOutput->sampleRate());
        if (!avSync) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(avSync.error());
        }
        auto componentBounds =
            MediaRealtimeAvSyncComponentBoundsPlanner::plan(
                plan.queues, plannedAudio);
        if (!componentBounds) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                componentBounds.error());
        }
        plan.avSyncComponentBounds = std::move(componentBounds).value();
        if (!publish && MediaRealtimeRequestClassifier::separateStreamsOutput(options)) {
            if (auto status = MediaRealtimeScheduledPacketizationPlanner::planAudioVideo(
                    plan.videoPlan.selected, plannedAudio, output, avSync.value()); !status) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    status.error());
            }
        }
        auto runtime = MediaRealtimeAvSyncRuntimePlanner::plan(
            plan, output, std::move(avSync).value(),
            std::move(outputSynchronization).value(), outputFrameRate,
            emission.value());
        if (!runtime) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                runtime.error());
        }
        if (accessUnitPeriod) {
            if (!runtime.value().planningFacts.inputVideoClockRate || !plan.videoPlan.maximumFrameDuplicationGap)
                return PlanResult::failure(ErrorInfo::notInitialized(
                    "Synchronized RTP display grid requires a prepared clock and gap"));
            auto grid = planMediaVideoDisplayGrid(runtime.value().groupKey.value(),
                *runtime.value().planningFacts.inputVideoClockRate,
                *plan.videoPlan.maximumFrameDuplicationGap, outputFrameRate);
            if (!grid) return PlanResult::failure(grid.error());
            plan.videoPlan.displayGrid = std::move(grid).value();
        }
        MediaRealtimeRuntimePlan selectedRuntime(
            std::in_place_type<MediaRealtimeAvSyncRuntimePlan>,
            std::move(runtime).value());
        MediaRealtimeRtpTranscodePlan completed(
            std::move(plan), std::move(selectedRuntime));
        if (auto status = MediaRealtimeTsInputPlanValidator::validate(
                completed.inputType, completed.input); !status) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                status.error());
        }
        if (auto status = validatePlannedProduct(completed); !status) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                status.error());
        }
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::success(
            std::move(completed));
    } else {
        if (!publish && MediaRealtimeRequestClassifier::separateStreamsOutput(options)) {
            auto packetization = MediaRealtimeScheduledPacketizationPlanner::planVideo(
                plan.videoPlan.selected, output.videoOutput, 90'000, 96);
            if (!packetization) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    packetization.error());
            }
            output.videoOutput.scheduledPacketization =
                std::move(packetization).value();
        }
        MediaRational sourceTimeBase;
        if (rawInput) {
            sourceTimeBase = MediaRational{
                1, rawInput->videoTransport.clockRate};
        } else if (preparedResource && preparedResource->captureFacts()) {
            const auto timeBase = preparedResource->captureFacts()->timestampTimeBase;
            sourceTimeBase = {timeBase.num, timeBase.den};
        } else {
            if (!preparedResource) {
                return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                    ::media::ErrorInfo::notInitialized(
                        "VideoOnly runtime requires its prepared video timing facts"));
            }
            const auto* videoSnapshot = preparedResource->inputStreamSnapshot(
                plan.videoPlan.sourceStreamIndex);
            if (videoSnapshot) {
                sourceTimeBase = videoSnapshot->time.timeBase;
            } else if (selectedTsProgram) {
                sourceTimeBase = std::visit(
                    [](const auto& selected) {
                        return selected.selection.video.timeBase;
                    },
                    *selectedTsProgram);
            }
        }
        if (plan.videoPlan.branchMode == MediaBranchMode::TranscodeFrame) {
            if (!publish) {
                plan.videoPlan.encodedOutputFanout = MediaVideoOutputFanoutPlan{
                    MediaVideoNoOutputPolicy::Consume, MediaVideoOutputOverflowPolicy::RecoverAtMediaBoundary};
                plan.videoPlan.outputFanout = MediaVideoOutputFanoutPlan{
                    MediaVideoNoOutputPolicy::Consume,
                    MediaVideoOutputOverflowPolicy::RecoverAtMediaBoundary};
            }
        }
        std::uint64_t replayPictures = 0;
        if (rawInput && plan.videoPlan.branchMode == MediaBranchMode::TranscodeFrame) {
            const auto rate = rawInput->video.frameRate;
            if (!preparedResource || rate.num <= 0 || rate.den <= 0 ||
                outputFrameRate.num <= 0 || outputFrameRate.den <= 0)
                return PlanResult::failure(ErrorInfo::notInitialized("RTP replay requires sealed video and cadence"));
            auto replay = preparedResource->rawRtpReplayAccessUnitBound();
            if (!replay) return PlanResult::failure(replay.error());
            auto numerator = MediaCheckedArithmetic::multiply(rate.den, outputFrameRate.num, "replay cadence numerator");
            auto denominator = MediaCheckedArithmetic::multiply(rate.num, outputFrameRate.den, "replay cadence denominator");
            if (!numerator || !denominator)
                return PlanResult::failure(numerator ? denominator.error() : numerator.error());
            auto pictures = MediaCheckedArithmetic::ceilScale(replay.value(), numerator.value(),
                denominator.value(), "RTP replay output pictures");
            if (!pictures) return PlanResult::failure(pictures.error());
            replayPictures = pictures.value();
        }
        auto runtime = MediaRealtimeVideoRuntimePlanner::plan(
            plan, std::move(output), options, sourceTimeBase,
            outputFrameRate, emission.value(), publication, replayPictures);
        if (!runtime) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                runtime.error());
        }
        if (plan.videoPlan.outputFanout) {
            plan.videoPlan.sourcePlaybackEpoch = MediaVideoSourceEpochPlan{
                MediaVideoSourceEpochAuthority::ProtocolSession,
                runtime.value().scheduling.initialGeneration,
                MediaVideoSourceIdentityTransition::ReplanSession};
        }
        MediaRealtimeRuntimePlan selectedRuntime(
            std::in_place_type<MediaRealtimeVideoRuntimePlan>,
            std::move(runtime).value());
        MediaRealtimeRtpTranscodePlan completed(
            std::move(plan), std::move(selectedRuntime));
        if (auto status = MediaRealtimeTsInputPlanValidator::validate(
                completed.inputType, completed.input); !status) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                status.error());
        }
        if (auto status = validatePlannedProduct(completed); !status) {
            return ::media::Result<MediaRealtimeRtpTranscodePlan>::failure(
                status.error());
        }
        return ::media::Result<MediaRealtimeRtpTranscodePlan>::success(
            std::move(completed));
    }
}

::media::Result<MediaRealtimeRtpTranscodePlan>
MediaRealtimeRtpTranscodePlanner::planPreparedInput(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimeInputStreamInfo& input,
    const MediaTsSelectedProgramPlan& selectedTsProgram)
{
    return planWithInput(
        request, &input, &selectedTsProgram, nullptr, nullptr, nullptr, nullptr,
        std::nullopt, nullptr, nullptr, nullptr);
}

::media::Result<MediaRealtimeTranscodePreflight> MediaRealtimeRtpTranscodePlanner::preflight(
    const MediaRealtimeRtpTranscodeRequest& request, std::stop_token cancellation)
{
    return preflightImpl(request, nullptr, cancellation);
}

::media::Result<MediaRealtimeTranscodePreflight> MediaRealtimeRtpTranscodePlanner::preflight(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimePreflightIo& io)
{
    return preflightImpl(request, &io, {});
}

::media::Result<MediaRealtimeTranscodePreflight> MediaRealtimeRtpTranscodePlanner::preflightImpl(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimePreflightIo* io, std::stop_token cancellation)
{
    if (auto status = validateRealtimeRequestNoIo(request); !status) {
        return ::media::Result<MediaRealtimeTranscodePreflight>::failure(status.error());
    }
    const auto deadline = request.input.type == RealtimeInputType::Hdmi
        ? std::chrono::steady_clock::time_point::max()
        : std::chrono::steady_clock::now() + std::chrono::milliseconds(*request.input.openTimeoutMs);
    const MediaPreparationControl control{deadline, cancellation};
    if (auto status = control.check("realtime input preparation"); !status)
        return ::media::Result<MediaRealtimeTranscodePreflight>::failure(status.error());
    if (request.input.type && *request.input.type == RealtimeInputType::RtpPort) {
        auto preparedSource = MediaStandaloneRtpVideoSource::begin(
            request.input, *request.parameters.execution.streamSet, control);
        if (!preparedSource) return ::media::Result<MediaRealtimeTranscodePreflight>::failure(preparedSource.error());
        auto& rtp = preparedSource.value();
        const auto rate = rtp.video.frameRate;
        auto preplannedVideo = planRawRtpVideoPipeline(request, std::move(rtp.video));
        if (!preplannedVideo)
            return ::media::Result<MediaRealtimeTranscodePreflight>::failure(preplannedVideo.error());
        auto sealed = std::move(rtp.capture).seal();
        if (!sealed) return ::media::Result<MediaRealtimeTranscodePreflight>::failure(sealed.error());
        auto resources = sealed.value().resources();
        if (!resources) return ::media::Result<MediaRealtimeTranscodePreflight>::failure(resources.error());
        const auto& source = resources.value();
        auto planned = planWithInput(
            request, nullptr, nullptr, &source.video, source.audio,
            &source.videoIngress, source.audioIngress, std::move(preplannedVideo).value(),
            rtp.detected ? &*rtp.detected : nullptr, &rate, &control);
        if (!planned) return ::media::Result<MediaRealtimeTranscodePreflight>::failure(planned.error());
        auto inputs = std::move(sealed).value().release();
        if (!inputs) return ::media::Result<MediaRealtimeTranscodePreflight>::failure(inputs.error());
        MediaRealtimeTranscodePreflight result(std::move(planned).value());
        result.prepared.emplace(std::move(inputs.value().video));
        result.preparedAudio = std::move(inputs.value().audio);
        return ::media::Result<MediaRealtimeTranscodePreflight>::success(std::move(result));
    }

    auto outputUrls = MediaRealtimeOutputPolicyPlanner::planUrls(request);
    if (!outputUrls) {
        return ::media::Result<MediaRealtimeTranscodePreflight>::failure(outputUrls.error());
    }
    auto pipelineOptions = planVideoPipelineOptions(request, outputUrls.value().video);
    if (!pipelineOptions) {
        return ::media::Result<MediaRealtimeTranscodePreflight>::failure(pipelineOptions.error());
    }
    auto scanned = MediaRealtimeInputPlanner::prepare(request, pipelineOptions.value(), io);
    if (!scanned) {
        return ::media::Result<MediaRealtimeTranscodePreflight>::failure(scanned.error());
    }
    MediaPreparedRealtimeInputScan scan = std::move(scanned).value();
    auto planned = planWithInput(
        request, &scan.streams,
        scan.selectedTsProgram ? &*scan.selectedTsProgram : nullptr,
        &scan.prepared, nullptr, nullptr, nullptr, std::nullopt, nullptr, nullptr, &control);
    if (!planned) {
        return ::media::Result<MediaRealtimeTranscodePreflight>::failure(planned.error());
    }
    MediaRealtimeTranscodePreflight result(
        std::move(planned).value());
    result.prepared.emplace(std::move(scan.prepared));
    return ::media::Result<MediaRealtimeTranscodePreflight>::success(std::move(result));
}


::media::Status MediaRealtimeRtpTranscodePlanner::validateRealtimeRequestNoIo(
    const MediaRealtimeRtpTranscodeRequest& request)
{
    return MediaRealtimeRequestValidator::validate(request);
}

::media::Status MediaRealtimeRtpTranscodePlanner::validatePlannedProduct(
    const MediaRealtimeRtpTranscodePlan& plan)
{
    if (!plan.resourceLedger) {
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "realtime plan lacks its graph resource ledger"));
    }
    if (auto status = MediaRealtimeGraphResourceLedgerPlanner::validate(
            *plan.resourceLedger);
        !status) {
        return status;
    }
    if (auto status = MediaRealtimeRtpInputPlanValidator::validate(
            plan.inputType, plan.input);
        !status) {
        return status;
    }
    const auto* avRuntime =
        std::get_if<MediaRealtimeAvSyncRuntimePlan>(&plan.runtime);
    if (avRuntime && avRuntime->isolatedAudioInput) {
        if (auto status = MediaRealtimeRtpInputPlanValidator::validate(
                RealtimeInputType::RtpPort,
                *avRuntime->isolatedAudioInput);
            !status) {
            return status;
        }
    }
    switch (plan.inputType) {
    case RealtimeInputType::RtpPort:
        if (plan.requiredPreparedInputKind &&
            *plan.requiredPreparedInputKind != MediaPreparedRealtimeInputKind::RawRtp) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "raw RTP plan requires node-owned transport or prepared raw RTP input"));
        }
        if (!plan.input.requiresPreparedInput ||
            *plan.input.requiresPreparedInput !=
                plan.requiredPreparedInputKind.has_value()) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "raw RTP prepared ownership differs from planner product"));
        }
        break;
    case RealtimeInputType::Hdmi:
        if (plan.requiredPreparedInputKind != MediaPreparedRealtimeInputKind::Capture ||
            !plan.capture || !plan.capture->videoBufferCount)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument("HDMI input requires a prepared capture plan"));
        break;
    case RealtimeInputType::Url:
        if (!plan.requiredPreparedInputKind ||
            *plan.requiredPreparedInputKind != MediaPreparedRealtimeInputKind::Generic) {
            return ::media::Status::failure(::media::ErrorInfo::notInitialized(
                "realtime URL plan requires prepared generic input"));
        }
        break;
    case RealtimeInputType::MpegTsUdp:
        if (!plan.requiredPreparedInputKind ||
            *plan.requiredPreparedInputKind != MediaPreparedRealtimeInputKind::MpegTs) {
            return ::media::Status::failure(::media::ErrorInfo::notInitialized(
                "MPEG-TS UDP plan requires prepared MPEG-TS input"));
        }
        break;
    default:
        return ::media::Status::failure(::media::ErrorInfo::unsupported(
            "realtime plan input type is not supported"));
    }
    return MediaRealtimeRuntimePlanValidator::validate(plan);
}
} // namespace media::ffmpeg::graph
