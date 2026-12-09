#include "internal/graph/runtime/resource/MediaPmrContainerGeometry.h"
#include "internal/graph/sync/lineage/MediaAudioLineageCapacity.h"
#include "internal/graph/planner/audio/MediaAudioEncoderFifoRetentionPlan.h"
#include "internal/graph/planner/capability/MediaRkmppDependencyIdentity.h"
#include "internal/graph/planner/capability/MediaWindowsFfmpegDependencyIdentity.h"

namespace media::ffmpeg::graph {

::media::Result<std::optional<MediaAudioEncoderLeasePlan>> MediaAudioEncoderFifoRetentionPlan::canonicalLeases(
    const MediaResolvedAudioOutputPlan& output) const
{
    using Result = ::media::Result<std::optional<MediaAudioEncoderLeasePlan>>;
    if (output.encoderName() != "aac" ||
        !(MediaWindowsFfmpegDependencyIdentity::matchesRuntime() ||
          MediaRkmppDependencyIdentity::matchesNativeAacRetention()))
        return Result::success(std::nullopt);

    const auto padding = output.initialPaddingSamples();
    if (!maximumFragments || frameSamples <= 0 || frameSamples != output.codecFrameSamples() ||
        !padding || *padding != frameSamples)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Native AAC retention differs from the prepared frame and priming contract"));

    // The audited encoder retains the first submitted frame, its priming
    // interval, and the current submission until receive drains its packet.
    // One nonempty fragment contains at least one sample.
    const auto submitted = 2ULL * static_cast<unsigned>(frameSamples) + static_cast<unsigned>(*padding);
    if (submitted > std::numeric_limits<std::size_t>::max() - maximumFragments)
        return Result::failure(::media::ErrorInfo::invalidArgument("AAC canonical lease bound overflows"));
    const auto capacity = maximumFragments + static_cast<std::size_t>(submitted);
    using Geometry = MediaStandardContainerGeometry;
    using Fragment = MediaAudioIntervalFragment;
    auto fifo = Geometry::deque<Fragment>(maximumFragments, true, true);
    auto mapper = Geometry::deque<Fragment>(static_cast<std::size_t>(submitted), true, true);
    auto keys = Geometry::vector<MediaAudioLineageKey>(capacity, true);
    auto pending = Geometry::vector<Fragment>(static_cast<std::size_t>(frameSamples), true);
    auto mapped = Geometry::vector<Fragment>(static_cast<std::size_t>(submitted), true);
    if (!fifo) return Result::failure(fifo.error());
    if (!mapper) return Result::failure(mapper.error());
    if (!keys) return Result::failure(keys.error());
    if (!pending) return Result::failure(pending.error());
    if (!mapped) return Result::failure(mapped.error());

    // Persistent owners survive each transaction. push, pop, submit and
    // receive execute serially on the same encoder worker.
    using Arithmetic = MediaCheckedArithmetic;
    auto push = Arithmetic::add(fifo.value().peakBytes, keys.value().peakBytes, "encoder FIFO push transaction");
    auto pop = Arithmetic::add(fifo.value().peakBytes, pending.value().peakBytes, "encoder FIFO take transaction");
    auto submit = Arithmetic::add(mapper.value().peakBytes, sizeof(MediaAudioIntervalAccumulator),
        "encoder mapper heap transaction");
    auto receive = Arithmetic::add(mapper.value().peakBytes, mapped.value().peakBytes, "encoder mapper take transaction");
    if (!push) return Result::failure(push.error());
    if (!pop) return Result::failure(pop.error());
    if (!submit) return Result::failure(submit.error());
    if (!receive) return Result::failure(receive.error());

    std::uint64_t total = (std::max)({push.value(), pop.value(), submit.value(), receive.value()});
    for (auto bytes : {fifo.value().retainedBytes, mapper.value().retainedBytes, pending.value().retainedBytes}) {
        auto sum = Arithmetic::add(total, bytes, "audio encoder lineage metadata");
        if (!sum) return Result::failure(sum.error());
        total = sum.value();
    }
    return Result::success(MediaAudioEncoderLeasePlan{capacity, total});
}
}
