#include "internal/graph/runtime/network/MediaDatagramPacingController.h"

#include "internal/graph/utils/MediaCheckedArithmetic.h"

#include <algorithm>
#include <limits>
#include <new>
#include <sstream>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

bool validContract(const MediaDatagramPacingContract& contract) noexcept
{
    return !contract.sessionKey.empty() && !contract.serviceScopeId.empty() &&
           contract.generation != 0 && contract.wireBytesPerSecond != 0 &&
           contract.maximumWireBytesPerSecond >=
               contract.wireBytesPerSecond &&
           contract.queueTimeLimit > MediaRunningTime::fromNanoseconds(0);
}

bool samePersistentService(const MediaDatagramPacingContract& left,
                           const MediaDatagramPacingContract& right) noexcept
{
    return left.sessionKey == right.sessionKey &&
           left.serviceScopeId == right.serviceScopeId &&
           left.wireBytesPerSecond == right.wireBytesPerSecond &&
           left.maximumWireBytesPerSecond ==
               right.maximumWireBytesPerSecond &&
           left.queueTimeLimit == right.queueTimeLimit;
}

} // namespace

MediaDatagramPacingController::MediaDatagramPacingController(
    MediaDatagramPacingContract contract) noexcept
    : m_contract(std::move(contract))
{
    m_telemetry.maximumWireBytesPerSecond =
        m_contract.wireBytesPerSecond;
}

::media::Result<std::unique_ptr<MediaDatagramPacingController>>
MediaDatagramPacingController::create(MediaDatagramPacingContract contract)
{
    using Result =
        ::media::Result<std::unique_ptr<MediaDatagramPacingController>>;
    if (!validContract(contract)) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Datagram pacing requires one complete service-scope contract"));
    }
    auto controller = std::unique_ptr<MediaDatagramPacingController>(
        new (std::nothrow) MediaDatagramPacingController(std::move(contract)));
    if (!controller) {
        return Result::failure(::media::ErrorInfo::allocationFailed(
            "MediaDatagramPacingController"));
    }
    return Result::success(std::move(controller));
}

::media::Status MediaDatagramPacingController::rebind(
    MediaDatagramPacingContract contract)
{
    if (!validContract(contract) || m_pending ||
        contract.generation <= m_contract.generation ||
        !samePersistentService(m_contract, contract)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Datagram pacing rejects an active reservation, generation rollback, or service-curve change"));
    }
    m_contract = std::move(contract);
    m_lastSubmittedSequence.reset();
    return ::media::Status::success();
}

::media::Result<MediaDatagramPacingDecision>
MediaDatagramPacingController::reserve(
    const MediaDatagramPacingJob& job,
    MediaRunningTime now)
{
    using Result = ::media::Result<MediaDatagramPacingDecision>;
    const auto zero = MediaRunningTime::fromNanoseconds(0);
    if (m_pending || job.generation != m_contract.generation ||
        job.endpointId == 0 || job.globalSequence == 0 || job.wireBytes == 0 ||
        job.queue.wireBytes < job.wireBytes ||
        job.queue.averageResidence < zero ||
        job.canonicalRelease < zero ||
        job.canonicalDeadline <= job.canonicalRelease || now < zero ||
        (m_lastObservedTime && now < *m_lastObservedTime) ||
        (m_lastSubmittedSequence &&
         job.globalSequence <= *m_lastSubmittedSequence)) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Datagram pacing job violates service identity, time, or global order"));
    }

    // Average queue time is a soft drain target. The managed service rate
    // and each datagram's immutable completion deadline remain hard limits.
    auto adjustedRate = m_contract.maximumWireBytesPerSecond;
    bool capacityLimited = true;
    if (job.queue.averageResidence < m_contract.queueTimeLimit) {
        auto remainingQueueTime = m_contract.queueTimeLimit.checkedSubtract(
            job.queue.averageResidence);
        if (!remainingQueueTime) {
            return Result::failure(remainingQueueTime.error());
        }
        auto requiredQueueRate = MediaCheckedArithmetic::ceilScale(
            job.queue.wireBytes, 1'000'000'000,
            static_cast<std::uint64_t>(
                remainingQueueTime.value().nanoseconds()),
            "Datagram WebRTC queue-time drain rate");
        if (!requiredQueueRate) {
            return Result::failure(requiredQueueRate.error());
        }
        auto candidateRate = (std::max)(m_contract.wireBytesPerSecond, requiredQueueRate.value());
        if (job.minimumPacingRate) candidateRate = (std::max)(candidateRate, *job.minimumPacingRate);
        capacityLimited = candidateRate > m_contract.maximumWireBytesPerSecond;
        adjustedRate = (std::min)(
            candidateRate, m_contract.maximumWireBytesPerSecond);
    }

    auto peakDuration = MediaCheckedArithmetic::ceilDurationNanoseconds(
        job.wireBytes, m_contract.maximumWireBytesPerSecond,
        "Datagram provisioned peak service duration");
    auto paceDuration = MediaCheckedArithmetic::ceilDurationNanoseconds(
        job.wireBytes, adjustedRate, "Datagram target pacing interval");
    if (!peakDuration || !paceDuration)
        return Result::failure(!peakDuration ? peakDuration.error() : paceDuration.error());
    const auto duration = MediaRunningTime::fromNanoseconds(peakDuration.value());
    const auto pacingInterval = MediaRunningTime::fromNanoseconds(paceDuration.value());
    auto notAfter = job.canonicalDeadline.checkedSubtract(duration);
    if (!notAfter) return Result::failure(notAfter.error());
    if ((std::max)(now, job.canonicalRelease) > notAfter.value())
        return Result::success(notAfter.value());

    // The local pacing target spaces ordinary packets. When that target is
    // infeasible, the shared arbiter still enforces the physical peak rate.
    const auto notBefore = m_theoreticalArrivalTime && *m_theoreticalArrivalTime <= notAfter.value()
        ? (std::max)(job.canonicalRelease, *m_theoreticalArrivalTime)
        : job.canonicalRelease;
    if (m_telemetry.reservedDatagrams ==
            (std::numeric_limits<std::uint64_t>::max)() ||
        (adjustedRate > m_contract.wireBytesPerSecond &&
         m_telemetry.rateAdaptations ==
             (std::numeric_limits<std::uint64_t>::max)()) ||
        (capacityLimited && m_telemetry.capacityLimitedReservations ==
             (std::numeric_limits<std::uint64_t>::max)())) {
        m_telemetry.counterSaturated = true;
        return Result::failure(::media::ErrorInfo::internalError(
            "Datagram pacing reservation telemetry overflowed"));
    }

    MediaDatagramPacingReservation reservation{
        job.globalSequence, notBefore, notAfter.value(), duration,
        adjustedRate};
    m_pending = PendingReservation{reservation, pacingInterval};
    m_lastObservedTime = now;
    if (adjustedRate > m_contract.wireBytesPerSecond) {
        ++m_telemetry.rateAdaptations;
    }
    if (capacityLimited) {
        ++m_telemetry.capacityLimitedReservations;
    }
    m_telemetry.maximumWireBytesPerSecond = (std::max)(
        m_telemetry.maximumWireBytesPerSecond, adjustedRate);
    ++m_telemetry.reservedDatagrams;
    return Result::success(reservation);
}

::media::Status MediaDatagramPacingController::cancelReservation(std::uint64_t generation)
{
    if (generation != m_contract.generation) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Datagram pacing cancellation differs from active generation"));
    }
    if (m_pending) {
        if (m_telemetry.cancelledReservations == (std::numeric_limits<std::uint64_t>::max)())
            return ::media::Status::failure(::media::ErrorInfo::internalError(
                "Datagram pacing cancellation counter overflowed"));
        m_pending.reset();
        ++m_telemetry.cancelledReservations;
    }
    return ::media::Status::success();
}

::media::Status MediaDatagramPacingController::markSubmitted(
    std::uint64_t globalSequence,
    MediaRunningTime submitStartedAt,
    MediaRunningTime submitCompletedAt) noexcept
{
    if (!m_pending ||
        globalSequence != m_pending->value.globalSequence ||
        submitStartedAt < m_pending->value.notBefore ||
        submitStartedAt > m_pending->value.notAfter ||
        submitCompletedAt < submitStartedAt ||
        (m_lastObservedTime && submitStartedAt < *m_lastObservedTime)) {
        std::ostringstream message;
        message << "Datagram pacing submit differs from its active GBRA reservation"
                << " sequence=" << globalSequence
                << " started_ns=" << submitStartedAt.nanoseconds()
                << " completed_ns=" << submitCompletedAt.nanoseconds();
        if (m_pending) {
            message << " reserved_sequence=" << m_pending->value.globalSequence
                    << " not_before_ns=" << m_pending->value.notBefore.nanoseconds()
                    << " not_after_ns=" << m_pending->value.notAfter.nanoseconds()
                    << " duration_ns=" << m_pending->value.serviceDuration.nanoseconds();
        }
        if (m_lastObservedTime) {
            message << " observed_ns=" << m_lastObservedTime->nanoseconds();
        }
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(message.str()));
    }
    auto lateness = submitStartedAt.checkedSubtract(m_pending->value.notBefore);
    if (!lateness) return ::media::Status::failure(lateness.error());
    // Like Linux sch_fq, compensate a late paced departure by at most half
    // of one interval. Idle release gaps earn no credit. The shared physical
    // arbiter still charges completed submissions at the provisioned peak.
    auto intervalNs = m_pending->pacingInterval.nanoseconds();
    if (m_theoreticalArrivalTime && *m_theoreticalArrivalTime == m_pending->value.notBefore)
        intervalNs -= (std::min)(intervalNs / 2, lateness.value().nanoseconds());
    auto nextTheoreticalArrival = submitStartedAt.checkedAdd(
        MediaRunningTime::fromNanoseconds(intervalNs));
    if (!nextTheoreticalArrival ||
        m_telemetry.submittedDatagrams ==
            (std::numeric_limits<std::uint64_t>::max)()) {
        m_telemetry.counterSaturated = true;
        return ::media::Status::failure(
            nextTheoreticalArrival
                ? ::media::ErrorInfo::internalError(
                      "Datagram pacing submit telemetry overflowed")
                : nextTheoreticalArrival.error());
    }
    if (lateness.value().nanoseconds() >
        m_telemetry.maximumSubmitLatenessNanoseconds) {
        m_telemetry.maximumSubmitLatenessNanoseconds =
            lateness.value().nanoseconds();
        m_telemetry.worstLateGlobalSequence = globalSequence;
    }

    m_theoreticalArrivalTime = nextTheoreticalArrival.value();
    m_lastObservedTime = submitCompletedAt;
    m_lastSubmittedSequence = globalSequence;
    m_pending.reset();
    ++m_telemetry.submittedDatagrams;
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
