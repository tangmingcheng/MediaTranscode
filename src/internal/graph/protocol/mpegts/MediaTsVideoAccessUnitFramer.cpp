#include "internal/graph/protocol/mpegts/MediaTsVideoAccessUnitFramer.h"

#include "internal/graph/protocol/codec/MediaVideoNalUnitScanner.h"

#include <algorithm>
#include <limits>

namespace media::ffmpeg::graph {
namespace {

using FramedResult = ::media::Result<std::span<const std::uint8_t>>;
constexpr std::size_t AnnexBOutputPrefixBytes = 4;

std::size_t nalHeaderBytes(MediaTsVideoCodec codec) noexcept
{
    return codec == MediaTsVideoCodec::H264 ? 1U : 2U;
}

::media::Result<MediaTsVideoFramingSize> invalid(const char* message)
{
    return ::media::Result<MediaTsVideoFramingSize>::failure(
        ::media::ErrorInfo::invalidArgument(message));
}

bool checkedAdd(std::size_t left,
                std::size_t right,
                std::size_t& output) noexcept
{
    if (right > std::numeric_limits<std::size_t>::max() - left) return false;
    output = left + right;
    return true;
}

bool validNalHeader(std::span<const std::uint8_t> nal,
                    MediaTsVideoCodec codec) noexcept
{
    if (nal.size() < nalHeaderBytes(codec)) return false;
    if (codec == MediaTsVideoCodec::H264) {
        const std::uint8_t type = nal[0] & 0x1F;
        return (nal[0] & 0x80) == 0 && type != 0 && type <= 23;
    }
    const std::uint8_t type = (nal[0] >> 1) & 0x3F;
    return (nal[0] & 0x80) == 0 && type <= 47 &&
        (nal[1] & 0x07) != 0;
}

::media::Result<std::size_t> convertLengthPrefixed(
    std::span<const std::uint8_t> payload,
    std::uint8_t lengthBytes,
    MediaTsVideoCodec codec,
    std::span<std::uint8_t> destination)
{
    std::size_t offset = 0;
    std::size_t outputSize = 0;
    while (offset < payload.size()) {
        if (payload.size() - offset < lengthBytes) {
            return ::media::Result<std::size_t>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "MPEG-TS video NAL length field is truncated"));
        }
        std::size_t nalSize = 0;
        for (std::size_t index = 0; index < lengthBytes; ++index) {
            nalSize = (nalSize << 8) | payload[offset + index];
        }
        offset += lengthBytes;
        if (nalSize == 0 || nalSize > payload.size() - offset ||
            !validNalHeader(payload.subspan(offset, nalSize), codec)) {
            return ::media::Result<std::size_t>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "MPEG-TS video NAL length or header is invalid"));
        }
        const auto begin = outputSize;
        if (!checkedAdd(outputSize, AnnexBOutputPrefixBytes, outputSize) ||
            !checkedAdd(outputSize, nalSize, outputSize)) {
            return ::media::Result<std::size_t>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "MPEG-TS video converted size overflows"));
        }
        if (outputSize > destination.size())
            return ::media::Result<std::size_t>::failure(::media::ErrorInfo::invalidArgument(
                "MPEG-TS NAL exceeds inspected frame size"));
        const std::uint8_t prefix[]{0, 0, 0, 1};
        std::copy_n(prefix, AnnexBOutputPrefixBytes, destination.data() + begin);
        std::copy_n(payload.data() + offset, nalSize, destination.data() + begin + AnnexBOutputPrefixBytes);
        offset += nalSize;
    }
    if (outputSize == 0) {
        return ::media::Result<std::size_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MPEG-TS video access unit is empty"));
    }
    return ::media::Result<std::size_t>::success(outputSize);
}

std::size_t writeParameterSets(
    const MediaTsMaterializedVideoConfig& config,
    std::span<std::uint8_t> output)
{
    std::size_t offset = 0;
    for (const auto& parameterSet : config.parameterSetsAnnexB()) {
        std::copy(parameterSet.begin(), parameterSet.end(),
                  output.begin() + offset);
        offset += parameterSet.size();
    }
    return offset;
}

::media::Result<std::size_t> parameterSetBytes(
    const MediaTsMaterializedVideoConfig& config, bool inject)
{
    std::size_t size = 0;
    if (inject) {
        for (const auto& parameterSet : config.parameterSetsAnnexB()) {
            if (!checkedAdd(size, parameterSet.size(), size)) {
                return ::media::Result<std::size_t>::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "MPEG-TS video parameter-set size overflows"));
            }
        }
    }
    return ::media::Result<std::size_t>::success(size);
}

} // namespace

::media::Result<std::size_t>
MediaTsVideoAccessUnitFramer::maximumFramedPayloadBytes(
    const MediaTsMaterializedVideoConfig& config,
    std::size_t maximumInputPayloadBytes,
    bool injectParameterSets)
{
    using Result = ::media::Result<std::size_t>;
    if (maximumInputPayloadBytes == 0) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "MPEG-TS video payload bound must be positive"));
    }
    std::size_t size = maximumInputPayloadBytes;
    const auto& contract = config.contract();
    if (contract.layout() == MediaTsNalLayout::LengthPrefixed) {
        const std::size_t lengthBytes = contract.nalLengthBytes();
        // Every accepted NAL consumes its length field and at least its header.
        const std::size_t maximumNals = size /
            (lengthBytes + nalHeaderBytes(contract.codec()));
        const std::size_t growthPerNal = AnnexBOutputPrefixBytes - lengthBytes;
        if (growthPerNal != 0 && maximumNals >
                (std::numeric_limits<std::size_t>::max() - size) / growthPerNal) {
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "MPEG-TS converted video payload bound overflows"));
        }
        size += maximumNals * growthPerNal;
    }
    auto injection = parameterSetBytes(config, injectParameterSets);
    if (!injection) return Result::failure(injection.error());
    if (!checkedAdd(size, injection.value(), size)) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "MPEG-TS framed video payload bound overflows"));
    }
    return Result::success(size);
}

::media::Result<MediaTsValidatedVideoPayload> MediaTsValidatedVideoPayload::inspect(
    const MediaTsVideoElementaryStreamContract& video, std::span<const std::uint8_t> payload)
{
    using Result = ::media::Result<MediaTsValidatedVideoPayload>;
    if (payload.empty()) return Result::failure(::media::ErrorInfo::invalidArgument("MPEG-TS video access unit is empty"));
    const auto annexB = video.layout() == MediaTsNalLayout::AnnexB;
    if (!annexB && video.layout() != MediaTsNalLayout::LengthPrefixed)
        return Result::failure(::media::ErrorInfo::invalidArgument("MPEG-TS video input layout is invalid"));
    auto layout = annexB
        ? ::media::Result<MediaEncodedPacketLayout>::success(MediaEncodedPacketLayout::startCodeDelimited())
        : MediaEncodedPacketLayout::lengthPrefixed(video.nalLengthBytes());
    if (!layout) return Result::failure(layout.error());
    const auto codec = video.codec() == MediaTsVideoCodec::H264 ? MediaAnnexBCodec::H264 : MediaAnnexBCodec::Hevc;
    auto facts = MediaVideoNalUnitScanner::inspect(payload, codec, layout.value());
    if (!facts) return Result::failure(facts.error());
    const auto growth = annexB ? 0U : AnnexBOutputPrefixBytes - video.nalLengthBytes();
    if (growth && facts.value().nalCount > ((std::numeric_limits<std::size_t>::max)() - payload.size()) / growth)
        return Result::failure(::media::ErrorInfo::invalidArgument("MPEG-TS converted video payload bound overflows"));
    return Result::success(MediaTsValidatedVideoPayload(video, payload,
        payload.size() + facts.value().nalCount * growth, facts.value().independentIdr));
}

static ::media::Result<MediaTsVideoFramingSize> framingSize(const MediaTsMuxPlan& plan,
    const MediaTsMaterializedVideoConfig& config, const MediaTsValidatedVideoPayload& payload, bool randomAccess)
{
    using Result = ::media::Result<MediaTsVideoFramingSize>;
    const auto& parameters = plan.parameters();
    if (config.contract() != parameters.video || payload.contract() != parameters.video)
        return invalid("MPEG-TS materialized video config mismatches the plan");
    auto injection = parameterSetBytes(config, (randomAccess || payload.independentIdr()) &&
        parameters.parameterSetPolicy == MediaTsParameterSetPolicy::BeforeRandomAccess);
    if (!injection) return Result::failure(injection.error());
    auto size = payload.annexBBytes();
    if (!checkedAdd(size, injection.value(), size))
        return invalid("MPEG-TS framed video size overflows");
    return Result::success({size, injection.value()});
}

::media::Result<MediaTsVideoFramingSize> MediaTsVideoAccessUnitFramer::measure(
    const MediaTsMuxPlan& plan,
    const MediaTsMaterializedVideoConfig& config,
    std::span<const std::uint8_t> payload,
    bool randomAccess)
{
    auto inspected = MediaTsValidatedVideoPayload::inspect(plan.parameters().video, payload);
    if (!inspected) return ::media::Result<MediaTsVideoFramingSize>::failure(inspected.error());
    return framingSize(plan, config, inspected.value(), randomAccess);
}

FramedResult MediaTsVideoAccessUnitFramer::frame(
    const MediaTsMuxPlan& plan,
    const MediaTsMaterializedVideoConfig& config,
    const MediaTsValidatedVideoPayload& validated,
    bool randomAccess,
    std::vector<std::uint8_t>& workspace)
{
    const auto payload = validated.bytes();
    auto size = framingSize(plan, config, validated, randomAccess);
    if (!size) return FramedResult::failure(size.error());
    const bool annexB = config.contract().layout() == MediaTsNalLayout::AnnexB;
    if (annexB && !size.value().parameterSetBytes) {
        workspace.clear();
        return FramedResult::success(payload);
    }
    workspace.resize(size.value().totalBytes);
    if (size.value().parameterSetBytes)
        writeParameterSets(config, workspace);
    auto output = std::span<std::uint8_t>(workspace).subspan(size.value().parameterSetBytes);
    if (annexB)
        std::copy(payload.begin(), payload.end(), output.begin());
    else {
        auto written = convertLengthPrefixed(payload, config.contract().nalLengthBytes(), config.contract().codec(), output);
        if (!written) return FramedResult::failure(written.error());
        if (written.value() != output.size()) return FramedResult::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS converted video differs from inspected size"));
    }
    return FramedResult::success(workspace);
}

} // namespace media::ffmpeg::graph
