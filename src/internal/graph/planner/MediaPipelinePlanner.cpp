#include "internal/graph/planner/MediaPipelinePlanner.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/planner/MediaPipelineCapabilityScanner.h"
#include "internal/graph/planner/video/MediaVideoOutputPlanner.h"
#include "internal/graph/planner/MediaPipelineScorer.h"
#include "internal/graph/planner/capability/MediaVideoEncoderCapabilityProbe.h"
#include "internal/graph/runtime/ffmpeg/FFmpegCodecPixelFormatCapability.h"
extern "C" {
#include <libavutil/pixdesc.h>
}
#include "internal/graph/planner/capability/MediaHardwareCapabilityProbe.h"
#include "internal/graph/planner/capability/MediaVideoCapabilityScanner.h"
#include "internal/graph/utils/MediaCodecNameUtils.h"
#include "internal/graph/utils/MediaUrlUtils.h"

#include "internal/graph/planner/MediaVideoFilterExecutionPlanner.h"
#include <algorithm>
#include <limits>
#include <sstream>
#include <utility>

namespace media::ffmpeg::graph {

namespace {

std::string stageDisplayName(const MediaPipelineStagePlan& stage)
{
    if (!stage.ffmpegName.empty()) {
        return stage.ffmpegName;
    }
    if (!stage.filterName.empty()) {
        return stage.filterName;
    }
    return stage.componentName;
}

std::string emptyAsNone(const std::string& value)
{
    return value.empty() ? std::string("none") : value;
}

bool isRkmppChain(const MediaPipelineChainPlan& chain) noexcept
{
    return chain.decoder.deviceKind() == MediaHardwareDeviceKind::RKMPP ||
           chain.encoder.deviceKind() == MediaHardwareDeviceKind::RKMPP;
}

bool sameFrameDomain(const MediaHardwareDescriptor& left,
                     const MediaHardwareDescriptor& right) noexcept
{
    return MediaPipelineScorer::sameFrameDomain(left, right) &&
           left.requiresHardwareDeviceContext == right.requiresHardwareDeviceContext &&
           left.requiresHardwareFramesContext == right.requiresHardwareFramesContext;
}

bool completeRkmppFrameContract(const MediaHardwareDescriptor& contract) noexcept
{
    return contract.deviceKind == MediaHardwareDeviceKind::RKMPP &&
           contract.frameKind == MediaHardwareFrameKind::Hardware &&
           contract.deviceName == "rkmpp" &&
           contract.pixelFormat == "drm_prime" &&
           contract.surfacePixelFormat == "nv12" &&
           contract.zeroCopyPreferred &&
           !contract.requiresHardwareDeviceContext &&
           !contract.requiresHardwareFramesContext;
}

::media::Status validateRkmppFrameContracts(
    const MediaPipelineChainPlan& chain,
    const MediaPipelinePlannerOptions& options)
{
    if (!chain.decoder.outputFrame || !chain.encoder.inputFrame) {
        return ::media::Status::failure(
            ::media::ErrorInfo::hardwareUnavailable(
                "RKMPP frame contract requires decoder output and encoder input"));
    }
    if (chain.transferDirection != MediaHardwareTransferDirection::None) {
        return ::media::Status::failure(
            ::media::ErrorInfo::hardwareUnavailable(
                "RKMPP frame contract requires no boundary transfer"));
    }

    const MediaHardwareDescriptor& decoderOutput = *chain.decoder.outputFrame;
    const MediaHardwareDescriptor& encoderInput = *chain.encoder.inputFrame;
    if (!completeRkmppFrameContract(decoderOutput) ||
        !completeRkmppFrameContract(encoderInput)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::hardwareUnavailable(
                "RKMPP frame contract is incomplete or not DRM PRIME/NV12 zero-copy"));
    }

    if (!chain.allHardware || !chain.sameHardwareDevice || !chain.zeroCopy ||
        !chain.decoder.hardware() || !chain.decoder.zeroCopy() ||
        !chain.encoder.hardware() || !chain.encoder.zeroCopy() ||
        !sameFrameDomain(decoderOutput, encoderInput)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::hardwareUnavailable(
                "RKMPP frame contract is inconsistent or crosses frame domains"));
    }

    if (!chain.filterActive) {
        if (!chain.filter.filterName.empty()) {
            return ::media::Status::failure(
                ::media::ErrorInfo::hardwareUnavailable(
                    "RKMPP frame contract forbids a source-size filter"));
        }
        return ::media::Status::success();
    }

    const auto expectedFilter = MediaVideoCapabilityScanner::planRkmppFilter({
        {options.probeWidth, options.probeHeight},
        options.targetWidth > 0 && options.targetHeight > 0
            ? std::optional(MediaSize{options.targetWidth, options.targetHeight}) : std::nullopt,
        MediaObservedVideoCadence{options.sourceFrameRate}, options.lowLatency});
    if (!expectedFilter) return ::media::Status::failure(expectedFilter.error());
    if (chain.filter.filterName != expectedFilter.value() ||
        !chain.filter.inputFrame || !chain.filter.outputFrame ||
        !completeRkmppFrameContract(*chain.filter.inputFrame) ||
        !completeRkmppFrameContract(*chain.filter.outputFrame) ||
        !sameFrameDomain(decoderOutput, *chain.filter.inputFrame) ||
        !sameFrameDomain(*chain.filter.inputFrame, *chain.filter.outputFrame) ||
        !sameFrameDomain(*chain.filter.outputFrame, encoderInput) ||
        !chain.filter.hardware() || !chain.filter.zeroCopy()) {
        return ::media::Status::failure(
            ::media::ErrorInfo::hardwareUnavailable(
                "RKMPP frame contract requires one complete zero-copy filter domain"));
    }

    return ::media::Status::success();
}

void logSelectedPlan(const MediaPipelinePlannerOptions& options,
                     const MediaPipelinePlan& plan)
{
    const MediaPipelineChainPlan& selected = plan.selected;
    const MediaHardwareDescriptor* encoderInput =
        selected.encoder.inputFrame ? &*selected.encoder.inputFrame : nullptr;

    std::ostringstream out;
    out << "branch_mode=" << mediaBranchModeName(plan.branchMode)
        << " selected_chain=" << selected.label
        << " score=" << selected.score
        << " source_stream=" << plan.sourceStreamIndex
        << " decoder=" << stageDisplayName(selected.decoder)
        << " filter=" << stageDisplayName(selected.filter)
        << " encoder=" << stageDisplayName(selected.encoder)
        << " encoder_pix_fmt=" << emptyAsNone(encoderInput ? encoderInput->pixelFormat : std::string())
        << " encoder_surface_fmt=" << emptyAsNone(encoderInput ? encoderInput->surfacePixelFormat : std::string())
        << " backend=" << mediaHardwareDeviceKindName(selected.decoder.deviceKind())
        << " zero_copy=" << (selected.zeroCopy ? "true" : "false");

    mediaGraphDiagnosticLog(options.diagnosticLogEnabled,
                            MediaGraphDiagnosticPhase::PlannerSelect,
                            out.str());
}

void logCopyPlan(const MediaPipelinePlannerOptions& options,
                 const MediaPipelinePlan& plan)
{
    std::ostringstream out;
    out << "branch_mode=" << mediaBranchModeName(plan.branchMode)
        << " source_stream=" << plan.sourceStreamIndex
        << " codec=" << plan.inputCodecName
        << " reason=" << plan.reason;

    mediaGraphDiagnosticLog(options.diagnosticLogEnabled,
                            MediaGraphDiagnosticPhase::PlannerSelect,
                            out.str());
}

::media::Status validateCommonPlannerOptions(const MediaPipelinePlannerOptions& options,
                                             const std::string& context)
{
    if (options.targetWidth < 0 || options.targetHeight < 0) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(context + " requires non-negative target dimensions"));
    }
    if ((options.targetWidth > 0) != (options.targetHeight > 0)) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(context + " requires target width and height together"));
    }
    return ::media::Status::success();
}

::media::Status validateRealtimePlannerOptions(const MediaPipelinePlannerOptions& options,
                                               const std::string& context)
{
    auto common = validateCommonPlannerOptions(options, context);
    if (!common) {
        return common;
    }
    if (options.openTimeoutMs <= 0 ||
        options.readTimeoutMs <= 0 ||
        options.analyzeDurationUs <= 0 ||
        options.probeSizeBytes <= 0) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(context + " requires explicit positive realtime input options"));
    }
    return ::media::Status::success();
}

::media::Status materializeVideoExecutionContract(
    MediaPipelineChainPlan& chain,
    const MediaPipelinePlannerOptions& options)
{
    auto source = MediaPipelinePlanner::materializeSourceExecutionContract(
        chain, MediaObservedVideoCadence{options.sourceFrameRate}, std::nullopt);
    if (!source) return source;
    return MediaVideoOutputPlanner::materializeExecutionContract(chain);
}

::media::Result<MediaPipelinePlan> buildVideoTranscodePlan(
    const MediaInputVideoStreamInfo& inputInfo,
    std::string inputPath,
    MediaPipelinePlannerOptions options,
    const MediaPipelineStagePlan* runningDecoder,
    MediaHardwareCapabilityProbe* outputProbe)
{
    MediaPipelinePlan plan;
    plan.inputPath = std::move(inputPath);
    plan.outputPath = std::move(options.outputPath);
    plan.diagnosticLogEnabled = options.diagnosticLogEnabled;

    plan.enabled = true;
    plan.sourceStreamIndex = inputInfo.streamIndex;
    plan.inputCodecName = canonicalCodecName(inputInfo.codecName);
    plan.outputCodecName = canonicalCodecName(options.outputCodecName.empty() ? plan.inputCodecName : options.outputCodecName);
    if (inputInfo.width > 0 && inputInfo.height > 0) {
        options.probeWidth = inputInfo.width;
        options.probeHeight = inputInfo.height;
    }
    if (inputInfo.frameRate.isKnown()) {
        options.sourceFrameRate = inputInfo.frameRate;
    }

    options.sourceColorRange = inputInfo.sourceColorRange;

    const bool resizeRequested = options.targetWidth > 0 || options.targetHeight > 0;
    const bool canCopyPackets =
        options.allowPacketCopy && !inputInfo.suppliedFrameFormat &&
        !resizeRequested &&
        !options.filterRequired &&
        plan.inputCodecName == plan.outputCodecName;
    plan.branchMode = canCopyPackets ? MediaBranchMode::CopyPacket : MediaBranchMode::TranscodeFrame;
    plan.reason = canCopyPackets ? "copy_packet" : "transcode_frame";

    {
        std::ostringstream out;
        out << "input=" << redactUrlUserInfo(plan.inputPath)
            << " branch_mode=" << mediaBranchModeName(plan.branchMode)
            << " source_stream=" << plan.sourceStreamIndex
            << " input_codec=" << plan.inputCodecName
            << " output_codec=" << plan.outputCodecName;
        mediaGraphDiagnosticLog(options.diagnosticLogEnabled,
                                MediaGraphDiagnosticPhase::PlannerInput,
                                out.str());
    }

    if (plan.branchMode == MediaBranchMode::CopyPacket) {
        logCopyPlan(options, plan);
        return ::media::Result<MediaPipelinePlan>::success(std::move(plan));
    }

    std::vector<MediaPipelineChainPlan> candidates;
    if (inputInfo.suppliedFrameFormat) {
        const auto format = *inputInfo.suppliedFrameFormat;
        const auto* name = av_get_pix_fmt_name(format);
        const MediaSize sourceSize{inputInfo.width, inputInfo.height};
        const MediaSize outputSize = resizeRequested
            ? MediaSize{options.targetWidth, options.targetHeight} : sourceSize;
        const bool scale = sourceSize != outputSize;
        if (!name || !sourceSize.isValid() || !outputSize.isValid())
            return ::media::Result<MediaPipelinePlan>::failure(::media::ErrorInfo::invalidArgument(
                "supplied video frames require known geometry and pixel format"));
        if (scale && !inputInfo.suppliedSurfaceFormat && !MediaHardwareCapabilityProbe::filterExists("scale"))
            return ::media::Result<MediaPipelinePlan>::failure(::media::ErrorInfo::unsupported(
                "host frame resizing requires the FFmpeg scale filter"));
        for (auto& encoder : MediaVideoOutputPlanner::planCandidates(plan.outputCodecName, outputSize)) {
            const auto* codec = avcodec_find_encoder_by_name(encoder.ffmpegName.c_str());
            if (!encoder.available || !codec || !ffmpegCodecSupportsPixelFormat(codec, format)) continue;
            auto& domain = *encoder.inputFrame;
            if (inputInfo.suppliedSurfaceFormat) {
                const auto* surface = av_get_pix_fmt_name(*inputInfo.suppliedSurfaceFormat);
                if (!surface || domain.frameKind != MediaHardwareFrameKind::Hardware ||
                    domain.pixelFormat != name || domain.surfacePixelFormat != surface ||
                    domain.requiresHardwareDeviceContext || domain.requiresHardwareFramesContext) continue;
            } else {
                domain.deviceKind = MediaHardwareDeviceKind::None;
                domain.deviceName.clear();
                domain.frameKind = MediaHardwareFrameKind::Software;
                domain.transferDirection = MediaHardwareTransferDirection::None;
                domain.pixelFormat = name;
                domain.surfacePixelFormat.clear();
                domain.framesContextName.clear();
                domain.requiresHardwareDeviceContext = false;
                domain.requiresHardwareFramesContext = false;
                domain.zeroCopyPreferred = false;
            }
            MediaPipelineChainPlan chain;
            chain.label = encoder.ffmpegName;
            chain.available = true;
            chain.score = encoder.priority;
            chain.filterImplementation = MediaVideoFilterImplementation::None;
            chain.transferDirection = MediaHardwareTransferDirection::None;
            if (scale) {
                chain.filterActive = true;
                chain.filter.role = MediaPipelineStageRole::Filter;
                if (inputInfo.suppliedSurfaceFormat) {
                    if (!completeRkmppFrameContract(domain)) continue;
                    auto description = MediaVideoCapabilityScanner::planRkmppFilter({
                        sourceSize, outputSize, MediaObservedVideoCadence{inputInfo.frameRate}, options.lowLatency});
                    if (!description) return ::media::Result<MediaPipelinePlan>::failure(description.error());
                    chain.filterImplementation = MediaVideoFilterImplementation::Rga;
                    chain.filter.filterName = std::move(description).value();
                    chain.filter.ffmpegName = chain.filter.filterName.substr(0, chain.filter.filterName.find('='));
                    if (!MediaHardwareCapabilityProbe::filterExists(chain.filter.ffmpegName)) continue;
                    chain.filter.hwaccelName = domain.deviceName;
                } else {
                    chain.filterImplementation = MediaVideoFilterImplementation::Generic;
                    chain.filter.ffmpegName = "scale";
                    chain.filter.filterName = "scale=w=" + std::to_string(outputSize.width) +
                                              ":h=" + std::to_string(outputSize.height);
                }
                chain.filter.available = true;
                chain.filter.inputFrame = domain;
                chain.filter.inputFrame->size = sourceSize;
                chain.filter.outputFrame = domain;
                auto execution = MediaVideoFilterExecutionPlanner::forNegotiatedOutput(
                    chain.filter.filterName, MediaVideoFrameLineageProduct::CanonicalInterval);
                if (!execution) return ::media::Result<MediaPipelinePlan>::failure(execution.error());
                chain.filterExecution = std::move(execution).value();
                chain.label = chain.filter.ffmpegName + "+" + chain.label;
            }
            chain.encoder = std::move(encoder);
            candidates.push_back(std::move(chain));
        }
    } else {
        candidates = MediaPipelineCapabilityScanner::enumerateVideoTranscodeCandidates(
            plan.inputCodecName, plan.outputCodecName, options);
    }
    if (runningDecoder) {
        std::erase_if(candidates, [&](const MediaPipelineChainPlan& candidate) {
            const auto& decoder = candidate.decoder;
            if (decoder.ffmpegName != runningDecoder->ffmpegName ||
                decoder.hwaccelName != runningDecoder->hwaccelName ||
                !decoder.outputFrame || !runningDecoder->outputFrame) return true;
            const auto& proposed = *decoder.outputFrame;
            const auto& active = *runningDecoder->outputFrame;
            return proposed.deviceKind != active.deviceKind ||
                proposed.frameKind != active.frameKind ||
                proposed.deviceName != active.deviceName ||
                proposed.pixelFormat != active.pixelFormat ||
                proposed.surfacePixelFormat != active.surfacePixelFormat ||
                proposed.framesContextName != active.framesContextName ||
                proposed.requiresHardwareDeviceContext != active.requiresHardwareDeviceContext ||
                proposed.requiresHardwareFramesContext != active.requiresHardwareFramesContext ||
                proposed.size.width != active.size.width ||
                proposed.size.height != active.size.height;
        });
        for (auto& candidate : candidates) candidate.decoder = *runningDecoder;
    }
    plan.candidates = inputInfo.suppliedFrameFormat ? std::move(candidates) : MediaPipelineScorer::scoreAndSortChains(std::move(candidates), options);

    if (plan.candidates.empty()) {
        return ::media::Result<MediaPipelinePlan>::failure(
            ::media::ErrorInfo::unsupported("no media pipeline candidates were generated"));
    }

    MediaHardwareCapabilityProbe hardwareProbe;
    std::optional<::media::ErrorInfo> lastCapabilityFailure;
    bool selected = false;
    for (MediaPipelineChainPlan& ranked : plan.candidates) {
        if (!ranked.available) {
            continue;
        }
        MediaPipelineChainPlan candidate = ranked;
        auto intent = MediaPipelinePlanner::normalizeEncodingRequest(inputInfo, options, candidate.encoder);
        if (!intent) {
            candidate.available = false;
            candidate.reason = intent.error().message;
            ranked = std::move(candidate);
            lastCapabilityFailure = intent.error();
            continue;
        }
        candidate.encoder.encoderRateControl = intent.value().open.rateControl;
        candidate.encoder.encoderOpenContract = intent.value().open;
        auto preflight = inputInfo.suppliedFrameFormat
            ? MediaVideoOutputPlanner::materializeExecutionContract(candidate)
            : MediaPipelinePlanner::preflightSelectedCandidate(
            candidate, options, outputProbe ? *outputProbe : hardwareProbe);
        if (preflight && inputInfo.suppliedFrameFormat) {
            preflight = MediaVideoEncoderCapabilityProbe::inspect(candidate.encoder,
                {inputInfo.sampleAspectRatio.isKnown() ? inputInfo.sampleAspectRatio : MediaRational{0, 1},
                 inputInfo.sourceColorRange, nullptr, nullptr,
                 mediaHardwareDeviceKindName(candidate.encoder.deviceKind()), inputInfo.suppliedSurfaceFormat});
        }
        if (!preflight) {
            candidate.available = false;
            candidate.reason = preflight.error().message;
            ranked = std::move(candidate);
            lastCapabilityFailure = preflight.error();
            continue;
        }
        ranked = candidate;
        plan.encodingRequest = std::move(intent).value();
        plan.selected = std::move(candidate);
        selected = true;
        break;
    }
    if (!selected) {
        return ::media::Result<MediaPipelinePlan>::failure(
            ::media::ErrorInfo::hardwareUnavailable(
                lastCapabilityFailure
                    ? "no planner-ranked hardware chain passed capability validation: " +
                          lastCapabilityFailure->message
                    : "no available planner-ranked hardware decoder/filter/encoder chain found"));
    }
    plan.filterActive = plan.selected.filterActive;
    auto completedRateControl = MediaVideoOutputPlanner::completePreparedRateControl(plan.selected);
    if (!completedRateControl) {
        return ::media::Result<MediaPipelinePlan>::failure(
            completedRateControl.error());
    }
    logSelectedPlan(options, plan);
    return ::media::Result<MediaPipelinePlan>::success(std::move(plan));
}

} // namespace

::media::Status MediaPipelinePlanner::materializeSourceExecutionContract(
    MediaVideoSourcePlan& source, const MediaVideoSourceTiming& timing,
    std::optional<MediaRational> consumerFrameRate)
{
    if (consumerFrameRate && (consumerFrameRate->num <= 0 || consumerFrameRate->den <= 0))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Decoder completion checks require a positive declared consumer rate"));
    // SourcePresentation requires picture identity across decoder reordering.
    // The opened backend capability check must authorize COPY_OPAQUE before
    // preparation publishes a usable source contract.
    source.decoderLineagePropagation = source.decoder.deviceKind() == MediaHardwareDeviceKind::RKMPP &&
        !std::holds_alternative<MediaSourcePresentationTiming>(timing)
        ? MediaVideoLineagePropagation::SubmissionOrder : MediaVideoLineagePropagation::CodecCopyOpaque;
    source.filterImplementation = !source.filterActive ? MediaVideoFilterImplementation::None
        : source.filter.deviceKind() == MediaHardwareDeviceKind::RKMPP
        ? MediaVideoFilterImplementation::Rga : MediaVideoFilterImplementation::Generic;
    source.filterExecution.reset();
    if (source.filterActive) {
        auto execution = MediaVideoFilterExecutionPlanner::forNegotiatedOutput(
            source.filter.filterName,
            std::holds_alternative<MediaObservedVideoCadence>(timing)
                ? MediaVideoFrameLineageProduct::CanonicalInterval
                : MediaVideoFrameLineageProduct::SourceDisplayPoint);
        if (!execution) return ::media::Status::failure(execution.error());
        source.filterExecution = std::move(execution).value();
    }
    source.decoderReceiveInterval.reset();
    if (source.decoder.deviceKind() == MediaHardwareDeviceKind::RKMPP) {
        const auto* cadence = std::get_if<MediaObservedVideoCadence>(&timing);
        if (!cadence && !consumerFrameRate)
            return ::media::Status::failure(::media::ErrorInfo::unsupported(
                "RKMPP completion checks require observed cadence or a declared consumer rate"));
        const auto checkRate = cadence ? cadence->rate : *consumerFrameRate;
        if (checkRate.num <= 0 || checkRate.den <= 0)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "RKMPP completion check rate must be positive"));
        // This backend can complete a frame after receive returned EAGAIN.
        // Canonical sources retain their observed-cadence check schedule.
        // Source presentation uses downstream consumption only for scheduling;
        // it says nothing about input density or decoded frame counts. This is
        // a recheck interval, not phase synchronization or a completion SLA.
        auto interval = MediaRunningTime::checkedFromTicks(
            1, checkRate.den, checkRate.num);
        if (!interval) return ::media::Status::failure(interval.error());
        if (interval.value().nanoseconds() <= 0) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "RKMPP decoder receive requires a positive completion check interval"));
        }
        source.decoderReceiveInterval = interval.value();
    }
    return ::media::Status::success();
}

::media::Result<std::vector<MediaVideoSourcePlan>> MediaPipelinePlanner::planVideoSourceCandidates(
    const MediaInputVideoStreamInfo& input, const MediaVideoSourcePlanningOptions& options,
    const MediaHardwareDescriptor& target)
{
    using Result = ::media::Result<std::vector<MediaVideoSourcePlan>>;
    const auto* cadence = std::get_if<MediaObservedVideoCadence>(&options.timing);
    if (options.timing.valueless_by_exception() || input.streamIndex < 0 ||
        input.width != options.sourceSize.width || input.height != options.sourceSize.height ||
        input.sampleAspectRatio.num <= 0 || input.sampleAspectRatio.den <= 0 ||
        (cadence && (cadence->rate.num <= 0 || cadence->rate.den <= 0 ||
            cadence->rate.num != input.frameRate.num || cadence->rate.den != input.frameRate.den)))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Source planning requires matching dimensions, cadence and authoritative SAR"));
    auto candidates = MediaVideoCapabilityScanner::enumerateSourceCandidates(input.codecName, options, target);
    if (!candidates) return Result::failure(candidates.error());
    for (auto& source : candidates.value()) {
        source = MediaPipelineScorer::scoreSource(std::move(source), target);
        auto execution = materializeSourceExecutionContract(source, options.timing, options.consumerFrameRate);
        if (!execution) return Result::failure(execution.error());
    }
    std::sort(candidates.value().begin(), candidates.value().end(), [](const auto& left, const auto& right) {
        return left.score != right.score ? left.score > right.score : left.label < right.label;
    });
    return candidates;
}

::media::Status MediaPipelinePlanner::preflightSelectedCandidate(
    MediaPipelineChainPlan& selected,
    const MediaPipelinePlannerOptions& options,
    MediaHardwareCapabilityProbe& hardwareProbe)
{
    if (auto status = materializeVideoExecutionContract(selected, options); !status) {
        return status;
    }
    if (isRkmppChain(selected)) {
        auto contractStatus = validateRkmppFrameContracts(selected, options);
        if (!contractStatus) {
            return contractStatus;
        }
    }
    return hardwareProbe.validate(selected, options);
}

const char* mediaPipelineStageRoleName(MediaPipelineStageRole role) noexcept
{
    switch (role) {
    case MediaPipelineStageRole::Decoder:
        return "decoder";
    case MediaPipelineStageRole::Filter:
        return "filter";
    case MediaPipelineStageRole::Encoder:
        return "encoder";
    }
    return "unknown";
}

const char* mediaHardwareDeviceKindName(MediaHardwareDeviceKind kind) noexcept
{
    switch (kind) {
    case MediaHardwareDeviceKind::Unknown:
        return "unknown";
    case MediaHardwareDeviceKind::None:
        return "software";
    case MediaHardwareDeviceKind::D3D11VA:
        return "d3d11va";
    case MediaHardwareDeviceKind::QSV:
        return "qsv";
    case MediaHardwareDeviceKind::CUDA:
        return "cuda";
    case MediaHardwareDeviceKind::VAAPI:
        return "vaapi";
    case MediaHardwareDeviceKind::DRMPrime:
        return "drm_prime";
    case MediaHardwareDeviceKind::RKMPP:
        return "rkmpp";
    case MediaHardwareDeviceKind::VideoToolbox:
        return "videotoolbox";
    case MediaHardwareDeviceKind::MediaCodec:
        return "mediacodec";
    }
    return "unknown";
}

const char* mediaHardwareFrameKindName(MediaHardwareFrameKind kind) noexcept
{
    switch (kind) {
    case MediaHardwareFrameKind::Unknown:
        return "unknown";
    case MediaHardwareFrameKind::Software:
        return "software";
    case MediaHardwareFrameKind::Hardware:
        return "hardware";
    case MediaHardwareFrameKind::HardwareMapped:
        return "hardware_mapped";
    }
    return "unknown";
}

::media::Result<MediaPipelinePlan> MediaPipelinePlanner::planVideoTranscodeFile(
    const std::string& inputPath,
    MediaPipelinePlannerOptions options)
{
    if (inputPath.empty()) {
        return ::media::Result<MediaPipelinePlan>::failure(
            ::media::ErrorInfo::invalidArgument("planVideoTranscodeFile requires input path"));
    }
    auto optionsStatus = validateCommonPlannerOptions(options, "planVideoTranscodeFile");
    if (!optionsStatus) {
        return ::media::Result<MediaPipelinePlan>::failure(optionsStatus.error());
    }

    auto inputInfo = MediaPipelineCapabilityScanner::detectInputVideoStreamInfo(inputPath);
    if (!inputInfo) {
        return ::media::Result<MediaPipelinePlan>::failure(inputInfo.error());
    }
    return buildVideoTranscodePlan(inputInfo.value(), inputPath, std::move(options), nullptr, nullptr);
}

::media::Result<MediaPipelinePlan> MediaPipelinePlanner::planVideoTranscodeRealtimeUrl(
    const std::string& inputUrl,
    MediaPipelinePlannerOptions options)
{
    if (inputUrl.empty()) {
        return ::media::Result<MediaPipelinePlan>::failure(
            ::media::ErrorInfo::invalidArgument("planVideoTranscodeRealtimeUrl requires input URL"));
    }
    auto optionsStatus = validateRealtimePlannerOptions(options, "planVideoTranscodeRealtimeUrl");
    if (!optionsStatus) {
        return ::media::Result<MediaPipelinePlan>::failure(optionsStatus.error());
    }

    auto inputInfo = MediaPipelineCapabilityScanner::detectRealtimeVideoStreamInfo(inputUrl, options);
    if (!inputInfo) {
        return ::media::Result<MediaPipelinePlan>::failure(inputInfo.error());
    }
    return buildVideoTranscodePlan(inputInfo.value(), inputUrl, std::move(options), nullptr, nullptr);
}

::media::Result<MediaPipelinePlan> MediaPipelinePlanner::planVideoTranscodeKnownInput(
    MediaInputVideoStreamInfo inputInfo,
    const std::string& inputUrl,
    MediaPipelinePlannerOptions options)
{
    if (inputUrl.empty()) {
        return ::media::Result<MediaPipelinePlan>::failure(
            ::media::ErrorInfo::invalidArgument("planVideoTranscodeKnownInput requires input URL"));
    }
    if (inputInfo.streamIndex < 0 || inputInfo.codecName.empty()) {
        return ::media::Result<MediaPipelinePlan>::failure(
            ::media::ErrorInfo::invalidArgument("planVideoTranscodeKnownInput requires stream index and codec"));
    }
    auto optionsStatus = validateCommonPlannerOptions(options, "planVideoTranscodeKnownInput");
    if (!optionsStatus) {
        return ::media::Result<MediaPipelinePlan>::failure(optionsStatus.error());
    }
    return buildVideoTranscodePlan(std::move(inputInfo), inputUrl, std::move(options), nullptr, nullptr);
}

::media::Result<MediaPipelinePlan> MediaPipelinePlanner::planVideoOutputBranch(
    MediaInputVideoStreamInfo inputInfo,
    const std::string& inputUrl,
    const MediaPipelineStagePlan& runningDecoder,
    MediaPipelinePlannerOptions options,
    MediaHardwareCapabilityProbe& outputProbe)
{
    if (inputUrl.empty() || inputInfo.streamIndex < 0 ||
        inputInfo.codecName.empty() || inputInfo.width <= 0 ||
        inputInfo.height <= 0 || !inputInfo.frameRate.isKnown() ||
        runningDecoder.role != MediaPipelineStageRole::Decoder ||
        !runningDecoder.available || !runningDecoder.outputFrame ||
        runningDecoder.ffmpegName.empty() || options.allowPacketCopy ||
        !outputProbe.hasSuppliedValidator()) {
        return ::media::Result<MediaPipelinePlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "video output planning requires a complete running decoder contract and frame transcode"));
    }
    if (auto status = validateCommonPlannerOptions(options, "planVideoOutputBranch"); !status) {
        return ::media::Result<MediaPipelinePlan>::failure(status.error());
    }
    return buildVideoTranscodePlan(inputInfo, inputUrl, std::move(options),
                                  &runningDecoder, &outputProbe);
}

::media::Result<MediaVideoEncodingRequestContract> MediaPipelinePlanner::normalizeEncodingRequest(
    const MediaInputVideoStreamInfo& source,
    const MediaPipelinePlannerOptions& options,
    const MediaPipelineStagePlan& selectedEncoder)
{
    using Result = ::media::Result<MediaVideoEncodingRequestContract>;
    MediaEncoderRateControlRequest rateControlRequest = options.encoderRateControl;
    if (!rateControlRequest.targetBitrateKbps() && source.bitrateBitsPerSecond > 0) {
        const auto kbps = source.bitrateBitsPerSecond / 1000 + (source.bitrateBitsPerSecond % 1000 != 0);
        if (kbps > std::numeric_limits<int>::max()) return Result::failure(
            ::media::ErrorInfo::invalidArgument("input bitrate exceeds planner rate-control range"));
        if (auto status = rateControlRequest.setPlannerDerivedTargetBitrate(static_cast<int>(kbps)); !status)
            return Result::failure(status.error());
    }
    const auto sourceRate = source.frameRate.isKnown() ? source.frameRate : options.sourceFrameRate;
    const auto frameRate = options.targetFrameRate.isKnown() ? options.targetFrameRate : sourceRate;
    const int sourceWidth = source.width > 0 ? source.width : options.probeWidth;
    const int sourceHeight = source.height > 0 ? source.height : options.probeHeight;
    auto open = MediaVideoOutputPlanner::planOpenContract(selectedEncoder,
        {options.targetWidth > 0 ? options.targetWidth : sourceWidth,
         options.targetHeight > 0 ? options.targetHeight : sourceHeight},
        frameRate, rateControlRequest, options.encoderOpenRequest,
        options.requiresIndependentIntraFrame ? MediaVideoEncoderUse::RealtimeRandomAccess :
        options.lowLatency ? MediaVideoEncoderUse::LowLatency : MediaVideoEncoderUse::General);
    if (!open) return Result::failure(open.error());
    return Result::success({canonicalCodecName(source.codecName),
        canonicalCodecName(options.outputCodecName.empty() ? source.codecName : options.outputCodecName),
        sourceWidth, sourceHeight, sourceRate,
        std::move(open).value(), options.filterRequired, options.allowPacketCopy});
}

} // namespace media::ffmpeg::graph
