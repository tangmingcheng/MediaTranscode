#include "internal/graph/planner/capability/MediaEncoderEmissionPreflightAdapter.h"

#include "internal/graph/planner/capability/MediaEncoderPacketCapacityPreflight.h"

#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
}

#include <limits>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

constexpr std::int64_t BitsPerKilobit = 1000;
constexpr std::int64_t BitsPerByte = 8;
constexpr char EffectiveCbrReencode[] = "effective_cbr_reencode";

::media::Result<std::int64_t> bitsFromKbits(int value, const char* field)
{
    if (value <= 0 ||
        value > (std::numeric_limits<std::int64_t>::max)() / BitsPerKilobit) {
        return ::media::Result<std::int64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                std::string("encoder emission ") + field +
                " is outside the FFmpeg range"));
    }
    return ::media::Result<std::int64_t>::success(
        static_cast<std::int64_t>(value) * BitsPerKilobit);
}

::media::Status conflict(const char* field)
{
    return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
        std::string("opened encoder readback conflicts with planned ") + field));
}

std::uint64_t ceilBytes(std::int64_t bits)
{
    return static_cast<std::uint64_t>(bits / BitsPerByte + (bits % BitsPerByte != 0));
}

::media::Result<std::uint64_t> burstBytes(
    std::uint64_t peakBytesPerSecond, std::uint64_t bufferBytes, MediaRational plannedCadence)
{
    auto peakBytesPerAccessUnit = MediaCheckedArithmetic::ceilScale(
        peakBytesPerSecond,
        static_cast<std::uint64_t>(plannedCadence.den),
        static_cast<std::uint64_t>(plannedCadence.num),
        "encoder peak bytes per access unit");
    return peakBytesPerAccessUnit
        ? MediaCheckedArithmetic::add(
              bufferBytes, peakBytesPerAccessUnit.value(),
              "encoder VBV and cadence emission burst")
        : peakBytesPerAccessUnit;
}

} // namespace

::media::Result<bool> MediaEncoderEmissionPreflightAdapter::advertisesCbrReencode(
    const std::string& encoderName)
{
    using Result = ::media::Result<bool>;
    const AVCodec* codec = avcodec_find_encoder_by_name(encoderName.c_str());
    if (!codec || !codec->priv_class) {
        return Result::failure(::media::ErrorInfo::unsupported(
            "cannot inspect private encoder capabilities for " + encoderName));
    }
    // A writable super_frame_retry_bits alone says nothing about the worker.
    const AVClass* options = codec->priv_class;
    const AVOption* state = av_opt_find(&options, EffectiveCbrReencode,
        nullptr, 0, AV_OPT_SEARCH_FAKE_OBJ);
    if (!state) return Result::success(false);
    constexpr int Readback = AV_OPT_FLAG_EXPORT | AV_OPT_FLAG_READONLY;
    if (state->type != AV_OPT_TYPE_INT || (state->flags & Readback) != Readback) {
        return Result::failure(::media::ErrorInfo::unsupported(
            "encoder CBR re-encode worker has no authoritative readback"));
    }
    return Result::success(true);
}

::media::Result<int> MediaEncoderEmissionPreflightAdapter::planSuperFrameRetryBits(
    const MediaEncoderRateControlPlan& contract, MediaRational cadence)
{
    using Result = ::media::Result<int>;
    if (!contract.maximumBitrateKbps || !contract.bufferSizeKbits ||
        cadence.num <= 0 || cadence.den <= 0)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "super-frame retry requires positive peak rate, VBV and cadence"));
    auto peak = bitsFromKbits(*contract.maximumBitrateKbps, "maximum rate");
    auto buffer = bitsFromKbits(*contract.bufferSizeKbits, "VBV");
    if (!peak || !buffer) return Result::failure(!peak ? peak.error() : buffer.error());
    auto bytes = burstBytes(ceilBytes(peak.value()), ceilBytes(buffer.value()), cadence);
    if (!bytes) return Result::failure(bytes.error());
    if (bytes.value() > static_cast<std::uint64_t>((std::numeric_limits<int>::max)() / BitsPerByte))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "super_frame_retry_bits exceeds the backend integer range"));
    return Result::success(static_cast<int>(bytes.value() * BitsPerByte));
}

::media::Status MediaEncoderEmissionPreflightAdapter::applySuperFrameRetry(
    AVCodecContext& context, std::optional<int> retryBits)
{
    if (!retryBits) return ::media::Status::success();
    if (*retryBits <= 0 || !context.priv_data)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "super_frame_retry_bits requires a positive threshold and encoder private context"));
    const int applied = av_opt_set_int(context.priv_data, "super_frame_retry_bits", *retryBits, 0);
    return FFmpegGraphError::statusFromCode(applied, "apply planner super_frame_retry_bits");
}

::media::Status MediaEncoderEmissionPreflightAdapter::applyBeforeOpen(
    AVCodecContext& context,
    const MediaEncoderRateControlPlan& contract)
{
    if (!contract.targetBitrateKbps) {
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "encoder emission preflight requires target rate"));
    }
    auto target = bitsFromKbits(*contract.targetBitrateKbps, "target rate");
    auto buffer = contract.bufferSizeKbits
        ? bitsFromKbits(*contract.bufferSizeKbits, "VBV")
        : ::media::Result<std::int64_t>::success(0);
    auto minimum = contract.minimumBitrateKbps
        ? bitsFromKbits(*contract.minimumBitrateKbps, "minimum rate")
        : ::media::Result<std::int64_t>::success(0);
    if (!target || !buffer || !minimum) {
        return ::media::Status::failure(
            !target ? target.error() : !buffer ? buffer.error() :
            minimum.error());
    }
    auto maximum = contract.maximumBitrateKbps
        ? bitsFromKbits(*contract.maximumBitrateKbps, "maximum rate")
        : ::media::Result<std::int64_t>::success(target.value());
    if (!maximum ||
        buffer.value() > (std::numeric_limits<int>::max)()) {
        return ::media::Status::failure(
            !maximum ? maximum.error() :
            ::media::ErrorInfo::invalidArgument(
                "encoder emission VBV exceeds AVCodecContext range"));
    }
    context.bit_rate = target.value();
    context.rc_min_rate = minimum.value();
    context.rc_max_rate = maximum.value();
    if (buffer.value() > 0) {
        context.rc_buffer_size = static_cast<int>(buffer.value());
    }
    if (contract.privateOption) {
        if (!context.priv_data) {
            return ::media::Status::failure(::media::ErrorInfo::unsupported(
                "encoder emission private contract has no backend context"));
        }
        const int applied = av_opt_set(
            context.priv_data, contract.privateOption->name.c_str(),
            contract.privateOption->value.c_str(), 0);
        if (applied < 0) {
            return FFmpegGraphError::statusFromCode(
                applied, "apply encoder emission preflight contract");
        }
    }
    return applySuperFrameRetry(context, contract.superFrameRetryBits);
}

::media::Result<MediaPreparedEncoderEmissionEnvelope>
MediaEncoderEmissionPreflightAdapter::readAfterOpen(
    const AVCodecContext& context,
    const MediaEncoderRateControlPlan& contract,
    MediaRational plannedCadence,
    MediaEncodedPacketLayout packetLayout,
    std::string authority,
    std::string backend)
{
    using Result = ::media::Result<MediaPreparedEncoderEmissionEnvelope>;
    if (!contract.targetBitrateKbps ||
        !plannedCadence.isKnown() || plannedCadence.num <= 0 ||
        plannedCadence.den <= 0 || authority.empty() || backend.empty()) {
        return Result::failure(::media::ErrorInfo::notInitialized(
            "encoder emission readback contract is incomplete"));
    }
    if (contract.mode == MediaRateControlMode::Cbr && contract.superFrameRetryBits) {
        std::int64_t active = 0;
        if (!context.priv_data ||
            av_opt_get_int(context.priv_data, EffectiveCbrReencode, 0, &active) < 0 ||
            active != 1) {
            return Result::failure(conflict("CBR re-encode worker").error());
        }
    }
    auto expectedTarget = bitsFromKbits(
        *contract.targetBitrateKbps, "target rate");
    auto expectedMaximum = bitsFromKbits(
        contract.maximumBitrateKbps.value_or(*contract.targetBitrateKbps),
        "maximum rate");
    auto expectedBuffer = contract.bufferSizeKbits
        ? bitsFromKbits(*contract.bufferSizeKbits, "VBV")
        : ::media::Result<std::int64_t>::success(0);
    if (!expectedTarget || !expectedMaximum || !expectedBuffer) {
        return Result::failure(
            !expectedTarget ? expectedTarget.error() :
            !expectedMaximum ? expectedMaximum.error() :
            expectedBuffer.error());
    }
    const auto effectiveMaximum = context.rc_max_rate > 0
        ? context.rc_max_rate : context.bit_rate;
    if (context.bit_rate <= 0 || effectiveMaximum <= 0) {
        return Result::failure(::media::ErrorInfo::notInitialized(
            "opened encoder did not expose effective rate readback"));
    }
    if (context.bit_rate != expectedTarget.value()) {
        return Result::failure(conflict("target rate").error());
    }
    if (effectiveMaximum != expectedMaximum.value()) {
        return Result::failure(conflict("maximum rate").error());
    }
    if (expectedBuffer.value() > 0 &&
        (context.rc_buffer_size <= 0 ||
         context.rc_buffer_size != expectedBuffer.value())) {
        return Result::failure(conflict("VBV").error());
    }
    if (context.rc_buffer_size < 0) {
        return Result::failure(::media::ErrorInfo::notInitialized(
            "opened encoder exposed an invalid negative VBV readback"));
    }
    if (context.framerate.num != plannedCadence.num ||
        context.framerate.den != plannedCadence.den) {
        return Result::failure(conflict("output cadence").error());
    }
    if (contract.privateOption) {
        std::int64_t effective = 0;
        const int read = av_opt_get_int(
            context.priv_data, contract.privateOption->name.c_str(), 0,
            &effective);
        if (read < 0) {
            return Result::failure(FFmpegGraphError::statusFromCode(
                read, "read encoder emission backend contract").error());
        }
        if (effective != contract.privateOption->expectedNumericValue) {
            return Result::failure(conflict("backend rate-control mode").error());
        }
    }
    const auto sustainedBytesPerSecond = ceilBytes(context.bit_rate);
    const auto peakBytesPerSecond = ceilBytes(effectiveMaximum);
    auto rateControlBurstBytes = burstBytes(peakBytesPerSecond,
        ceilBytes(context.rc_buffer_size), plannedCadence);
    if (!rateControlBurstBytes) {
        return Result::failure(rateControlBurstBytes.error());
    }
    auto packetCapacity = MediaEncoderPacketCapacityPreflight::derive(
        context, backend, rateControlBurstBytes.value());
    if (!packetCapacity) return Result::failure(packetCapacity.error());
    if (context.max_b_frames < 0) {
        return Result::failure(::media::ErrorInfo::notInitialized(
            "opened encoder did not expose a valid retained-frame bound"));
    }
    const auto retainedFrames =
        static_cast<std::uint64_t>(context.max_b_frames) + 1U;
    authority += "; " + packetCapacity.value().authority;
    if (context.rc_buffer_size <= 0) {
        authority += "; opened-encoder-vbv=not-exposed";
    }
    const std::optional<std::uint64_t> effectiveVbvBufferBits =
        context.rc_buffer_size > 0
            ? std::optional<std::uint64_t>(
                  static_cast<std::uint64_t>(context.rc_buffer_size))
            : std::nullopt;
    return Result::success(MediaPreparedEncoderEmissionEnvelope{
        sustainedBytesPerSecond, peakBytesPerSecond,
        effectiveVbvBufferBits,
        packetCapacity.value().maximumAccessUnitPayloadBytes,
        rateControlBurstBytes.value(),
        static_cast<std::uint64_t>(plannedCadence.num),
        static_cast<std::uint64_t>(plannedCadence.den),
        retainedFrames,
        std::move(packetLayout),
        std::move(authority), std::move(backend)});
}

} // namespace media::ffmpeg::graph
