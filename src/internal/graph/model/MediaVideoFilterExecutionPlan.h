#pragma once

#include "internal/graph/model/MediaGraphTypes.h"
#include "internal/graph/model/MediaVideoFrameLineageProduct.h"
#include <string>
#include <cstdint>
#include <optional>

namespace media::ffmpeg::graph {

enum class MediaVideoFilterInputConsumption { ImmediateSingleOutput };

enum class MediaVideoFilterTimingAuthority { PreparedEncoderMetadata, SourceFrame };
// Source isolation and encoder filtering may be in the same synchronization
// domain. Each owns a distinct registry and must acknowledge each generation.
inline constexpr char MediaVideoFilterIdentity[] = "video_filter";
inline constexpr char MediaVideoSourceCopyIdentity[] = "video_source_copy";
inline constexpr const char* mediaVideoFilterLineageIdentity(MediaVideoFilterTimingAuthority timing) noexcept
{
    switch (timing) {
    case MediaVideoFilterTimingAuthority::SourceFrame: return MediaVideoSourceCopyIdentity;
    case MediaVideoFilterTimingAuthority::PreparedEncoderMetadata: return MediaVideoFilterIdentity;
    }
    return "";
}

enum class MediaVideoFilterAspectPolicy { PreserveSourceAspect };
enum class MediaVideoFilterAllocation { NegotiatedOutput, IndependentOutputPool };
enum class MediaVideoFilterCompletion { NegotiatedOutput, SynchronousOnReturn };

struct MediaVideoFilterIsolationEvidence final {
    std::string filterDescription;
    MediaVideoFilterAllocation allocation;
    MediaVideoFilterCompletion completion;
    std::string allocationAuthority;
    std::string completionAuthority;
    std::uint64_t maximumRetainedInputFrames;
    std::string inputRetentionAuthority;
    friend bool operator==(const MediaVideoFilterIsolationEvidence&, const MediaVideoFilterIsolationEvidence&) = default;
};

struct MediaVideoFilterExecutionPlan final {
    MediaVideoFilterTimingAuthority timing;
    MediaVideoFrameLineageProduct frameProduct;
    MediaVideoFilterAspectPolicy aspect;
    MediaVideoFilterIsolationEvidence output;
    MediaRational sourceFrameRate;
    MediaRational sourceSampleAspectRatio;
    std::optional<MediaVideoFilterInputConsumption> inputConsumption;

    bool valid() const noexcept
    {
        if (inputConsumption && *inputConsumption != MediaVideoFilterInputConsumption::ImmediateSingleOutput) return false;
        if (frameProduct != MediaVideoFrameLineageProduct::CanonicalInterval &&
            frameProduct != MediaVideoFrameLineageProduct::SourceDisplayPoint) return false;
        // Isolating a synchronized decoded picture precedes interval construction.
        // This stage must return an independent surface and the exact picture
        // token, not associate an output with the most recent input slot.
        if (timing == MediaVideoFilterTimingAuthority::SourceFrame &&
            frameProduct == MediaVideoFrameLineageProduct::SourceDisplayPoint &&
            (inputConsumption || output.allocation != MediaVideoFilterAllocation::IndependentOutputPool ||
             output.completion != MediaVideoFilterCompletion::SynchronousOnReturn)) return false;
        if (output.filterDescription.empty() || aspect != MediaVideoFilterAspectPolicy::PreserveSourceAspect) return false;
        if (timing != MediaVideoFilterTimingAuthority::PreparedEncoderMetadata &&
            (timing != MediaVideoFilterTimingAuthority::SourceFrame ||
             sourceFrameRate.num <= 0 || sourceFrameRate.den <= 0 ||
             sourceSampleAspectRatio.num < 0 || sourceSampleAspectRatio.den <= 0)) return false;
        if (output.allocation == MediaVideoFilterAllocation::NegotiatedOutput)
            return timing == MediaVideoFilterTimingAuthority::PreparedEncoderMetadata &&
                output.completion == MediaVideoFilterCompletion::NegotiatedOutput &&
                output.maximumRetainedInputFrames == 0 && output.inputRetentionAuthority.empty();
        return output.allocation == MediaVideoFilterAllocation::IndependentOutputPool &&
            output.completion == MediaVideoFilterCompletion::SynchronousOnReturn &&
            !output.allocationAuthority.empty() && !output.completionAuthority.empty() &&
            !output.inputRetentionAuthority.empty();
    }
};

} // namespace media::ffmpeg::graph
