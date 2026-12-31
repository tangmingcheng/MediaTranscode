#include "internal/graph/sync/lineage/MediaVideoLineageDerivation.h"
#include "internal/graph/sync/lineage/MediaDecodedVideoPresentation.h"
#include <array>
#include <new>

extern "C" {
#include <libavutil/mathematics.h>
}

namespace media::ffmpeg::graph {

::media::Result<std::shared_ptr<const MediaCanonicalLineage>>
deriveMediaVideoLineage(
    const MediaCanonicalLineage& source,
    std::int64_t sourcePts,
    std::int64_t outputPts,
    std::int64_t outputDuration,
    MediaRational timeBase)
{
    if (auto status = validateMediaCanonicalLineage(source); !status) {
        return ::media::Result<
            std::shared_ptr<const MediaCanonicalLineage>>::failure(
                status.error());
    }
    if (!timeBase.isKnown() || outputDuration <= 0) {
        return ::media::Result<
            std::shared_ptr<const MediaCanonicalLineage>>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Video lineage derivation requires time base and duration"));
    }
    const AVRational sourceTimeBase{timeBase.num, timeBase.den};
    const std::int64_t offsetNs = av_rescale_q(
        outputPts - sourcePts, sourceTimeBase,
        AVRational{1, 1'000'000'000});
    auto presentation = source.presentation.checkedAdd(
        MediaRunningTime::fromNanoseconds(offsetNs));
    if (!presentation) {
        return ::media::Result<
            std::shared_ptr<const MediaCanonicalLineage>>::failure(
                presentation.error());
    }
    const std::int64_t durationNs = av_rescale_q(
        outputDuration, sourceTimeBase, AVRational{1, 1'000'000'000});
    return ::media::Result<
        std::shared_ptr<const MediaCanonicalLineage>>::success(
            std::make_shared<const MediaCanonicalLineage>(
                MediaCanonicalLineage{
                    presentation.value(), presentation.value(),
                    MediaRunningTime::fromNanoseconds(durationNs),
                    MediaDecodeOrderMode::PresentationOrderNoReorder,
                    source.identity,
                    source.mappingConfidence, source.generation,
                    source.videoContributions}));
}

::media::Result<std::shared_ptr<const MediaCanonicalLineage>>
deriveMediaVideoLineage(
    const MediaVideoDisplayLineage& display,
    std::int64_t outputPts, std::int64_t nextPts, MediaRational timeBase,
    const std::optional<MediaVideoGridBoundary>& previousEnd,
    std::string_view outputIdentity, MediaOutputAccessUnitSequence sequence,
    MediaVideoCanvasRectangle rectangle)
try
{
    using Result = ::media::Result<std::shared_ptr<const MediaCanonicalLineage>>;
    if (!display.accessUnit || nextPts <= outputPts)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "A display contribution requires an AU and increasing output grid ticks"));
    const auto& au = *display.accessUnit;
    // Adjacent intervals share a single committed boundary even when the
    // selected AUs carry different sender-report slopes after reordering.
    // Only the first interval and explicit gaps start a fresh projection.
    auto begin = previousEnd && outputPts == previousEnd->pts
        ? ::media::Result<MediaRunningTime>::success(previousEnd->presentation)
        : projectMediaDecodedVideoPresentation(au, outputPts, timeBase);
    if (!begin) return Result::failure(begin.error());
    if (previousEnd && (outputPts < previousEnd->pts || begin.value() < previousEnd->presentation))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video grid interval regressed across a source clock update"));
    auto end = projectMediaDecodedVideoPresentation(au, nextPts, timeBase);
    if (!end) return Result::failure(end.error());
    auto duration = end.value().checkedSubtract(begin.value());
    if (!duration) return Result::failure(duration.error());
    if (duration.value().nanoseconds() <= 0)
        return Result::failure(::media::ErrorInfo::invalidArgument("Video grid duration is not positive"));
    const std::array contributions{MediaCanonicalVideoContribution{
        0, rectangle, MediaVideoDisplaySourceStamp{au.identity, display.decodedSequence,
            au.generation, au.mappingConfidence, display.presentation}}};
    return createMediaCanonicalOutputLineage(begin.value(), std::nullopt, duration.value(),
        MediaDecodeOrderMode::PresentationOrderNoReorder, outputIdentity, MediaScheduledStream::Video,
        sequence, au.mappingConfidence, au.generation, contributions);
}
catch (const std::bad_alloc&)
{
    return ::media::Result<std::shared_ptr<const MediaCanonicalLineage>>::failure(
        ::media::ErrorInfo::allocationFailed("Video display contribution allocation failed"));
}

} // namespace media::ffmpeg::graph
