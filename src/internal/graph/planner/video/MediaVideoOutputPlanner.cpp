#include "internal/graph/planner/video/MediaVideoOutputPlanner.h"

#include "internal/graph/planner/MediaEncoderRateControlPlanner.h"
#include "internal/graph/planner/capability/MediaVideoCapabilityScanner.h"

#include "internal/graph/planner/capability/MediaEncoderEmissionPreflightAdapter.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace media::ffmpeg::graph {

std::vector<MediaPipelineStagePlan> MediaVideoOutputPlanner::planCandidates(
    const std::string& codecName, MediaSize outputSize)
{
    auto candidates = MediaVideoCapabilityScanner::enumerateEncoderCandidates(codecName, outputSize);
    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& left, const auto& right) {
        return left.priority > right.priority;
    });
    return candidates;
}

::media::Result<MediaEncoderOpenContract> MediaVideoOutputPlanner::planOpenContract(
    const MediaPipelineStagePlan& encoder, MediaSize outputSize,
    MediaRational outputFrameRate, const MediaEncoderRateControlRequest& rateControlRequest,
    const MediaVideoTranscodeParameters& request, MediaVideoEncoderUse use)
{
    using Result = ::media::Result<MediaEncoderOpenContract>;
    if (encoder.role != MediaPipelineStageRole::Encoder || encoder.ffmpegName.empty() ||
        outputSize.width <= 0 || outputSize.height <= 0 || !outputFrameRate.isKnown()) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "output encoder planning requires explicit encoder identity, dimensions and cadence"));
    }
    const bool lowLatency = use != MediaVideoEncoderUse::General;
    auto rateControl = MediaEncoderRateControlPlanner::plan(encoder.ffmpegName,
        encoder.deviceKind(), rateControlRequest, outputFrameRate, lowLatency);
    if (!rateControl) return Result::failure(rateControl.error());
    auto& plan = rateControl.value();
    const bool rkmppVideo = encoder.deviceKind() == MediaHardwareDeviceKind::RKMPP &&
        (encoder.ffmpegName == "h264_rkmpp" || encoder.ffmpegName == "hevc_rkmpp");
    bool retryOversize = rkmppVideo && use == MediaVideoEncoderUse::RealtimeComposition &&
        plan.mode == MediaRateControlMode::Vbr;
    if (rkmppVideo && use == MediaVideoEncoderUse::RealtimeRandomAccess &&
        plan.mode == MediaRateControlMode::Cbr) {
        auto worker = MediaEncoderEmissionPreflightAdapter::advertisesCbrReencode(encoder.ffmpegName);
        if (!worker) return Result::failure(worker.error());
        retryOversize = worker.value();
    }
    if (retryOversize) {
        auto bits = MediaEncoderEmissionPreflightAdapter::planSuperFrameRetryBits(plan, outputFrameRate);
        if (!bits) return Result::failure(bits.error());
        plan.superFrameRetryBits = bits.value();
    }
    const bool nvenc = encoder.ffmpegName == "h264_nvenc" ||
        encoder.ffmpegName == "hevc_nvenc" || encoder.ffmpegName == "av1_nvenc";
    return Result::success({encoder.ffmpegName, outputSize.width, outputSize.height,
        outputFrameRate, std::move(rateControl).value(), request.quality, request.preset,
        request.tune, request.profile, request.level, request.gop, request.bFrames,
        request.globalHeader, lowLatency, lowLatency && nvenc
            ? MediaEncoderOutputBuffering::Immediate
            : MediaEncoderOutputBuffering::BackendManaged,
        (use == MediaVideoEncoderUse::RealtimeRandomAccess || use == MediaVideoEncoderUse::RealtimeComposition) &&
            (encoder.ffmpegName == "h264_nvenc" || encoder.ffmpegName == "hevc_nvenc")});
}

::media::Status MediaVideoOutputPlanner::materializeExecutionContract(MediaVideoOutputPlan& output)
{
    if (output.encoder.role != MediaPipelineStageRole::Encoder ||
        !output.encoder.inputFrame || output.encoder.deviceKind() == MediaHardwareDeviceKind::Unknown) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "output encoder execution requires its selected frame domain"));
    }
    const bool rkmpp = output.encoder.deviceKind() == MediaHardwareDeviceKind::RKMPP;
    output.encoderLineagePropagation = rkmpp
        ? MediaVideoLineagePropagation::SubmissionOrder : MediaVideoLineagePropagation::CodecCopyOpaque;
    output.encoderAbortPolicy = rkmpp
        ? MediaVideoEncoderAbortPolicy::DrainThenAbort : MediaVideoEncoderAbortPolicy::Immediate;
    return ::media::Status::success();
}

::media::Status MediaVideoOutputPlanner::completePreparedRateControl(MediaVideoOutputPlan& output)
{
    auto& encoder = output.encoder;
    if (!encoder.encoderRateControl || !encoder.encoderOpenContract || !encoder.preparedEmission) {
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "encoder rate-control completion requires open and prepared emission contracts"));
    }
    auto completed = *encoder.encoderRateControl;
    if (!completed.bufferSizeKbits) {
        constexpr std::uint64_t BitsPerKilobit = 1000;
        const auto effectiveBits = encoder.preparedEmission->effectiveVbvBufferBits;
        if (effectiveBits) {
            if (*effectiveBits == 0 || *effectiveBits % BitsPerKilobit != 0 ||
                *effectiveBits / BitsPerKilobit > static_cast<std::uint64_t>(
                    (std::numeric_limits<int>::max)())) {
                return ::media::Status::failure(::media::ErrorInfo::notInitialized(
                    "opened encoder did not expose an exactly representable effective VBV readback"));
            }
            completed.bufferSizeKbits = static_cast<int>(*effectiveBits / BitsPerKilobit);
        }
    }
    encoder.encoderRateControl = std::move(completed);
    encoder.encoderOpenContract->rateControl = *encoder.encoderRateControl;
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
