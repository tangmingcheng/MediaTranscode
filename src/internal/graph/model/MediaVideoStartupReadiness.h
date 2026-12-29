#pragma once

#include "media_transcode/Result.h"
#include <string_view>
#include <optional>

namespace media::ffmpeg::graph {

enum class MediaVideoStartupReadiness { IntervalCoverage, DecodedPresentationSpan, AccessUnitPresentationSpan };

// Both packet startup products feed the same post-release frame-rate stage.
inline constexpr bool mediaVideoStartupUsesFrameRate(
    std::optional<MediaVideoStartupReadiness> readiness) noexcept
{
    return readiness == MediaVideoStartupReadiness::IntervalCoverage ||
           readiness == MediaVideoStartupReadiness::AccessUnitPresentationSpan;
}

inline constexpr bool mediaVideoStartupUsesSourceAccessUnit(MediaVideoStartupReadiness readiness) noexcept
{
    return readiness == MediaVideoStartupReadiness::AccessUnitPresentationSpan ||
           readiness == MediaVideoStartupReadiness::DecodedPresentationSpan;
}

inline constexpr std::optional<bool> mediaVideoStartupKeyFrameRequirement(
    MediaVideoStartupReadiness readiness) noexcept
{
    switch (readiness) {
    case MediaVideoStartupReadiness::AccessUnitPresentationSpan:
    case MediaVideoStartupReadiness::IntervalCoverage: return true;
    case MediaVideoStartupReadiness::DecodedPresentationSpan: return false;
    }
    return std::nullopt;
}

inline ::media::Result<std::string_view> encodeMediaVideoStartupReadiness(
    MediaVideoStartupReadiness value)
{
    using R = ::media::Result<std::string_view>;
    switch (value) {
    case MediaVideoStartupReadiness::AccessUnitPresentationSpan: return R::success("access_unit_presentation_span");
    case MediaVideoStartupReadiness::IntervalCoverage: return R::success("interval_coverage");
    case MediaVideoStartupReadiness::DecodedPresentationSpan: return R::success("decoded_presentation_span");
    }
    return R::failure(::media::ErrorInfo::invalidArgument("Unknown video startup readiness"));
}

inline ::media::Result<MediaVideoStartupReadiness> decodeMediaVideoStartupReadiness(
    std::string_view value)
{
    using R = ::media::Result<MediaVideoStartupReadiness>;
    if (value == "access_unit_presentation_span") return R::success(MediaVideoStartupReadiness::AccessUnitPresentationSpan);
    if (value == "interval_coverage") return R::success(MediaVideoStartupReadiness::IntervalCoverage);
    if (value == "decoded_presentation_span") return R::success(MediaVideoStartupReadiness::DecodedPresentationSpan);
    return R::failure(::media::ErrorInfo::invalidArgument("Unknown video startup readiness"));
}

} // namespace media::ffmpeg::graph
