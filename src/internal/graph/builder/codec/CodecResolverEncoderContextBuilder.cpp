#include "internal/graph/builder/codec/CodecResolverEncoderContextBuilder.h"
#include "internal/graph/builder/codec/MediaVideoEncoderPlanOptionCodec.h"
#include "internal/graph/planner/capability/MediaEncoderOpenContractAdapter.h"
#include "internal/graph/nodes/MediaRequiredNodeOptions.h"

#include "internal/graph/builder/codec/CodecResolverEncoderFormatPlanner.h"
#include "internal/graph/builder/codec/MediaEncoderRateControlOptionAdapter.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/nodes/metadata/CodecResolverHardwareFrames.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/runtime/ffmpeg/MediaFfmpegCopyOpaqueCapability.h"
#include "internal/graph/sync/lineage/MediaVideoLineageCopyOpaqueOption.h"

#include <charconv>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
}

namespace media::ffmpeg::graph {
namespace {

std::string optionValue(const MediaNodeOptions* options, const std::string& key, std::string missingValue = {})
{
    return options ? options->value(key, std::move(missingValue)) : std::move(missingValue);
}

::media::Result<std::optional<int>> intOption(const MediaNodeOptions* options, const std::string& key)
{
    if (!options) {
        return ::media::Result<std::optional<int>>::success(std::nullopt);
    }

    const std::string value = options->value(key);
    if (value.empty()) {
        return ::media::Result<std::optional<int>>::success(std::nullopt);
    }

    int parsed = 0;
    const char* begin = value.data();
    const char* end = value.data() + value.size();
    const auto result = std::from_chars(begin, end, parsed);
    if (result.ec != std::errc{} || result.ptr != end) {
        return ::media::Result<std::optional<int>>::failure(
            ::media::ErrorInfo::invalidArgument("CodecResolverEncoderContextBuilder invalid integer option: " + key));
    }

    return ::media::Result<std::optional<int>>::success(parsed);
}

::media::Result<std::optional<bool>> boolOption(const MediaNodeOptions* options, const std::string& key)
{
    if (!options) {
        return ::media::Result<std::optional<bool>>::success(std::nullopt);
    }

    const std::string value = options->value(key);
    if (value.empty()) {
        return ::media::Result<std::optional<bool>>::success(std::nullopt);
    }

    if (value == "1" || value == "true" || value == "yes" || value == "on") {
        return ::media::Result<std::optional<bool>>::success(true);
    }
    if (value == "0" || value == "false" || value == "no" || value == "off") {
        return ::media::Result<std::optional<bool>>::success(false);
    }

    return ::media::Result<std::optional<bool>>::failure(
        ::media::ErrorInfo::invalidArgument("CodecResolverEncoderContextBuilder invalid boolean option: " + key));
}

void setPrivateOption(AVCodecContext* context, const std::string& key, const std::string& value)
{
    if (!context || !context->priv_data || key.empty() || value.empty()) {
        return;
    }

    av_opt_set(context->priv_data, key.c_str(), value.c_str(), 0);
}

::media::Status validateRequest(const CodecResolverEncoderContextBuildRequest& request)
{
    if (!request.frameInput || !request.options) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("CodecResolverEncoderContextBuilder requires explicit raw-frame input facts"));
    }
    return ::media::Status::success();
}

::media::Status applyQualityByRateControlMode(AVCodecContext* encoderContext,
                                              const std::string& rcMode,
                                              const std::optional<int>& quality)
{
    if (!quality) {
        return ::media::Status::success();
    }

    if (*quality < 0) {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument("CodecResolverEncoderContextBuilder rejects negative quality"));
    }

    const std::string value = std::to_string(*quality);
    if (rcMode == "crf") {
        setPrivateOption(encoderContext, "crf", value);
        return ::media::Status::success();
    }

    if (rcMode == "auto") {
        setPrivateOption(encoderContext, "quality", value);
        setPrivateOption(encoderContext, "q", value);
        return ::media::Status::success();
    }

    return ::media::Status::failure(
        ::media::ErrorInfo::invalidArgument("CodecResolverEncoderContextBuilder rejects quality without crf/auto rate control"));
}

} // namespace

::media::Result<CodecResolverEncoderContextBuildResult> CodecResolverEncoderContextBuilder::build(
    const CodecResolverEncoderContextBuildRequest& request)
{
    auto validation = validateRequest(request);
    if (!validation) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(validation.error());
    }

    const MediaNodeOptions* options = request.options;
    const auto& frameInput = *request.frameInput;

    const std::string plannedEncoder = optionValue(options, MediaTranscodeOptionKey::PlannedEncoder);
    if (plannedEncoder.empty() || plannedEncoder == "auto") {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            ::media::ErrorInfo::invalidArgument("CodecResolverEncoderContextBuilder requires planner-selected encoder"));
    }

    const AVCodec* encoder = avcodec_find_encoder_by_name(plannedEncoder.c_str());
    if (!encoder) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            ::media::ErrorInfo::unsupported("CodecResolverEncoderContextBuilder encoder not found: " + plannedEncoder));
    }

    auto formatPlanResult = CodecResolverEncoderFormatPlanner::build(
        CodecResolverEncoderFormatPlanRequest{ encoder, options });
    if (!formatPlanResult) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(formatPlanResult.error());
    }
    const CodecResolverEncoderFormatPlan formatPlan = formatPlanResult.value();

    const auto requiredPositive = [&](const char* key) {
        return requiredPositiveIntNodeOption(options, "CodecResolverEncoderContextBuilder", key);
    };
    auto fpsNum = requiredPositive(MediaTranscodeOptionKey::VideoFpsNum);
    if (!fpsNum) return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(fpsNum.error());
    auto fpsDen = requiredPositive(MediaTranscodeOptionKey::VideoFpsDen);
    if (!fpsDen) return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(fpsDen.error());
    const AVRational frameRate{fpsNum.value(), fpsDen.value()};
    auto width = requiredPositive(MediaTranscodeOptionKey::VideoWidth);
    if (!width) return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(width.error());
    auto height = requiredPositive(MediaTranscodeOptionKey::VideoHeight);
    if (!height) return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(height.error());
    const int targetWidth = width.value();
    const int targetHeight = height.value();

    CodecResolverEncoderContextBuildResult result;
    result.hardwareFramesFormat = formatPlan.hardwareFramesFormat;
    result.surfaceSoftwareFormat = formatPlan.surfaceSoftwareFormat;

    auto encoderContext = ::media::ffmpeg::makeCodecContext(encoder);
    if (!encoderContext) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            ::media::ErrorInfo::allocationFailed("CodecResolverEncoderContextBuilder failed: avcodec_alloc_context3 returned null"));
    }

    encoderContext->width = targetWidth;
    auto lowLatency = requiredBoolNodeOption(options,
        "CodecResolverEncoderContextBuilder", "encoder.low_latency");
    if (!lowLatency) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            lowLatency.error());
    }
    MediaEncoderOpenContractAdapter::applyLowLatency(
        *encoderContext, lowLatency.value());
    encoderContext->height = targetHeight;
    encoderContext->pix_fmt = formatPlan.encoderPixelFormat;
    encoderContext->sw_pix_fmt = formatPlan.surfaceSoftwareFormat;
    encoderContext->time_base = AVRational{ frameRate.den, frameRate.num };
    encoderContext->framerate = frameRate;
    encoderContext->sample_aspect_ratio = AVRational{ frameInput.sampleAspectRatio.num,
                                                      frameInput.sampleAspectRatio.den };
    encoderContext->color_range = frameInput.colorRange;
    encoderContext->color_primaries = frameInput.colorPrimaries;
    encoderContext->color_trc = frameInput.colorTransfer;
    encoderContext->colorspace = frameInput.colorSpace;
    auto copyOpaque = parseMediaVideoLineageCopyOpaqueOption(
        options, "video.lineage.encoder_copy_opaque");
    if (!copyOpaque) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            copyOpaque.error());
    }
    if (request.preparationLineage) {
        if ((options && options->has("video.lineage.capacity")) ||
            (*request.preparationLineage != MediaVideoLineagePropagation::CodecCopyOpaque &&
             *request.preparationLineage != MediaVideoLineagePropagation::SubmissionOrder))
            return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(::media::ErrorInfo::invalidArgument(
                "Prepared encoder requires one explicit lineage authority"));
        copyOpaque = ::media::Result<bool>::success(
            *request.preparationLineage == MediaVideoLineagePropagation::CodecCopyOpaque);
    }
    if (copyOpaque.value()) {
#if defined(AV_CODEC_FLAG_COPY_OPAQUE)
        if (auto status = requireMediaFfmpegCopyOpaqueCapability(); !status) {
            return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
                status.error());
        }
        encoderContext->flags |= AV_CODEC_FLAG_COPY_OPAQUE;
#else
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            requireMediaFfmpegCopyOpaqueCapability().error());
#endif
    }

    auto globalHeader = boolOption(options, MediaTranscodeOptionKey::VideoGlobalHeader);
    if (!globalHeader) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(globalHeader.error());
    }
    if (globalHeader.value().value_or(false)) {
        encoderContext->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    if (!options) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "CodecResolverEncoderContextBuilder requires planner options"));
    }
    auto rateControlPlan =
        MediaEncoderRateControlOptionAdapter::applyBeforeOpen(
            *encoderContext, *options);
    if (!rateControlPlan) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            rateControlPlan.error());
    }

    auto gop = intOption(options, MediaTranscodeOptionKey::VideoGop);
    if (!gop) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(gop.error());
    }
    if (gop.value()) {
        if (*gop.value() < 0) {
            return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
                ::media::ErrorInfo::invalidArgument("CodecResolverEncoderContextBuilder rejects negative gop"));
        }
        encoderContext->gop_size = *gop.value();
    }

    auto bframes = intOption(options, MediaTranscodeOptionKey::VideoBFrames);
    if (!bframes) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(bframes.error());
    }
    if (bframes.value()) {
        if (*bframes.value() < 0) {
            return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
                ::media::ErrorInfo::invalidArgument("CodecResolverEncoderContextBuilder rejects negative bframes"));
        }
        encoderContext->max_b_frames = *bframes.value();
    }

    if (formatPlan.requiresHardwareDeviceContext && !request.hardwareDevice) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "CodecResolverEncoderContextBuilder requires the planner-selected hardware device context"));
    }

    if (formatPlan.requiresHardwareFramesContext) {
        auto initialPoolSize = intOption(
            options, "encoder.hardware_frames.initial_pool_surfaces");
        if (!initialPoolSize || !initialPoolSize.value() ||
            *initialPoolSize.value() <= 0) {
            return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
                !initialPoolSize
                    ? initialPoolSize.error()
                    : ::media::ErrorInfo::notInitialized(
                          "CodecResolverEncoderContextBuilder requires a planner-owned hardware frame pool size"));
        }
        const std::string poolAuthority = optionValue(
            options, "encoder.hardware_frames.pool_authority");
        if (poolAuthority.empty()) {
            return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
                ::media::ErrorInfo::notInitialized(
                    "CodecResolverEncoderContextBuilder requires the hardware frame pool authority"));
        }
        auto framesStatus = configureEncoderHardwareFrames(encoderContext.get(),
                                                           request.hardwareDevice,
                                                           result.hardwareFramesFormat,
                                                           result.surfaceSoftwareFormat,
                                                           targetWidth,
                                                           targetHeight,
                                                           *initialPoolSize.value(),
                                                           poolAuthority.c_str());
        if (!framesStatus) {
            return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(framesStatus.error());
        }
    } else if (formatPlan.requiresHardwareDeviceContext) {
        encoderContext->hw_device_ctx = av_buffer_ref(request.hardwareDevice);
        if (!encoderContext->hw_device_ctx) {
            return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
                ::media::ErrorInfo::allocationFailed(
                    "CodecResolverEncoderContextBuilder failed to reference hardware device"));
        }
    }

    const std::string rcMode =
        mediaRateControlModeName(rateControlPlan.value().mode);

    setPrivateOption(encoderContext.get(), "preset", optionValue(options, MediaTranscodeOptionKey::VideoPreset));
    setPrivateOption(encoderContext.get(), "profile", optionValue(options, MediaTranscodeOptionKey::VideoProfile));
    setPrivateOption(encoderContext.get(), "tune", optionValue(options, MediaTranscodeOptionKey::VideoTune));
    setPrivateOption(encoderContext.get(), "level", optionValue(options, MediaTranscodeOptionKey::VideoLevel));

    auto quality = intOption(options, MediaTranscodeOptionKey::VideoQuality);
    if (!quality) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(quality.error());
    }
    auto qualityStatus = applyQualityByRateControlMode(encoderContext.get(),
                                                       rcMode,
                                                       quality.value());
    if (!qualityStatus) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(qualityStatus.error());
    }

    auto outputBuffering = MediaVideoEncoderPlanOptionCodec::decodeOutputBuffering(options);
    if (!outputBuffering) return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(outputBuffering.error());
    if (auto status = MediaEncoderOpenContractAdapter::applyOutputBuffering(
            *encoderContext, outputBuffering.value()); !status)
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(status.error());
    auto forceIdr = requiredBoolNodeOption(options, "CodecResolverEncoderContextBuilder", "encoder.force_idr_on_intra_request");
    if (!forceIdr) return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(forceIdr.error());
    if (auto status = MediaEncoderOpenContractAdapter::applyForcedIdr(*encoderContext, forceIdr.value()); !status)
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(status.error());
    const int openRet = avcodec_open2(encoderContext.get(), encoder, nullptr);
    if (openRet < 0) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            FFmpegGraphError::statusFromCode(openRet, "avcodec_open2(video encoder " + plannedEncoder + ")").error());
    }
    if (auto status = MediaEncoderRateControlOptionAdapter::verifyAfterOpen(
            *encoderContext, rateControlPlan.value()); !status) {
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            status.error());
    }

    if (auto status = MediaEncoderOpenContractAdapter::verifyOutputBuffering(
            *encoderContext, outputBuffering.value()); !status)
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(status.error());
    if (auto status = MediaEncoderOpenContractAdapter::verifyForcedIdr(*encoderContext, forceIdr.value()); !status)
        return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(status.error());
    ::media::ffmpeg::BufferRefPtr device;
    if (request.hardwareDevice) {
        device.reset(av_buffer_ref(request.hardwareDevice));
        if (!device) return ::media::Result<CodecResolverEncoderContextBuildResult>::failure(
            ::media::ErrorInfo::allocationFailed("Encoder reopen device reference"));
    }
    encoderContext.get_deleter().encoderRecipe =
        std::make_shared<CodecResolverEncoderReopenRecipe>(CodecResolverEncoderReopenRecipe{
            *request.frameInput, *options, std::move(device), request.preparationLineage,
            formatPlan.generationReset, formatPlan.requiresHardwareFramesContext});
    result.context = std::move(encoderContext);
    return ::media::Result<CodecResolverEncoderContextBuildResult>::success(std::move(result));
}

} // namespace media::ffmpeg::graph
