#include "internal/graph/planner/realtime/MediaDatagramPacingRatePlanner.h"

#include "internal/graph/utils/MediaCheckedArithmetic.h"

#include <algorithm>

namespace media::ffmpeg::graph {
namespace {

constexpr std::uint64_t WebRtcNoFeedbackPacingNumerator = 5;
constexpr std::uint64_t WebRtcNoFeedbackPacingDenominator = 2;

} // namespace

::media::Result<std::uint64_t>
MediaDatagramPacingRatePlanner::requiredWireBytesPerSecond(
    const MediaWireTrafficEnvelope& wire,
    MediaRunningTime maximumResidence)
{
    constexpr std::uint64_t NanosecondsPerSecond = 1'000'000'000;
    if (wire.sustainedWireBytesPerSecond == 0 ||
        wire.peakWireBytesPerSecond < wire.sustainedWireBytesPerSecond ||
        wire.burstWireBytes == 0 ||
        maximumResidence <= MediaRunningTime::fromNanoseconds(0)) {
        return ::media::Result<std::uint64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Datagram pacing-rate planning requires complete wire demand and a positive immutable residence"));
    }
    auto burstDrainRate = MediaCheckedArithmetic::ceilScale(
        wire.burstWireBytes, NanosecondsPerSecond,
        static_cast<std::uint64_t>(maximumResidence.nanoseconds()),
        "Datagram immutable-residence burst drain rate");
    if (!burstDrainRate) return burstDrainRate;
    auto baseline = baselineWireBytesPerSecond(wire);
    if (!baseline) return baseline;
    return ::media::Result<std::uint64_t>::success((std::max)({
        baseline.value(), burstDrainRate.value()}));
}

::media::Result<std::uint64_t>
MediaDatagramPacingRatePlanner::baselineWireBytesPerSecond(
    const MediaWireTrafficEnvelope& wire)
{
    auto noFeedbackPacingRate = MediaCheckedArithmetic::ceilScale(
        wire.sustainedWireBytesPerSecond,
        WebRtcNoFeedbackPacingNumerator,
        WebRtcNoFeedbackPacingDenominator,
        "WebRTC no-feedback default pacing rate");
    if (!noFeedbackPacingRate) return noFeedbackPacingRate;
    return ::media::Result<std::uint64_t>::success(
        (std::max)(wire.peakWireBytesPerSecond, noFeedbackPacingRate.value()));
}

::media::Result<std::uint64_t>
MediaDatagramPacingRatePlanner::serviceBudgetAfterHandoffs(
    std::uint64_t budgetNs, std::uint64_t handoffs, MediaRunningTime releaseJitter)
{
    using Result = ::media::Result<std::uint64_t>;
    // The first partition is ready for publication. Reserve the planned release
    // jitter for each subsequent handoff, without moving any packet deadline.
    auto handoffCost = MediaCheckedArithmetic::multiply(handoffs,
        static_cast<std::uint64_t>(releaseJitter.nanoseconds()), "Atomic batch release jitter");
    if (!handoffCost) return Result::failure(handoffCost.error());
    return Result::success(budgetNs - (std::min)(budgetNs, handoffCost.value()));
}

::media::Result<std::uint64_t>
MediaDatagramPacingRatePlanner::drainRateForWireBytes(
    std::uint64_t wireBytes, std::uint64_t datagrams,
    std::uint64_t budgetNs, std::uint64_t peakRate)
{
    using Result = ::media::Result<std::uint64_t>;
    if (!datagrams || wireBytes < datagrams || !peakRate)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Datagram drain rate requires positive packet costs and service capacity"));
    // N rounded-up packet times can exceed the rounded aggregate by N-1 ns.
    if (budgetNs <= datagrams - 1) return Result::success(peakRate);
    const auto mediaNs = budgetNs - (datagrams - 1);
    auto peakTime = MediaCheckedArithmetic::ceilDurationNanoseconds(
        wireBytes, peakRate, "Datagram peak service");
    if (!peakTime) return Result::failure(peakTime.error());
    if (mediaNs <= static_cast<std::uint64_t>(peakTime.value())) return Result::success(peakRate);
    return MediaCheckedArithmetic::ceilScale(wireBytes, 1'000'000'000, mediaNs,
        "Datagram pacing demand");
}

} // namespace media::ffmpeg::graph
