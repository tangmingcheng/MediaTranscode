#include "internal/graph/runtime/network/MediaDatagramTransmitEvidenceCollector.h"

#include <algorithm>
#include <limits>
#include <new>

namespace media::ffmpeg::graph {

MediaDatagramTransmitEvidenceCollector::MediaDatagramTransmitEvidenceCollector(
    std::uint64_t generation,
    std::uint64_t maximumTrackedDatagrams,
    std::optional<MediaDatagramTransmitEvidencePlan> plan,
    std::optional<MediaDatagramTransmitKernelSchedulePlan> kernelSchedule) noexcept
    : m_socketGeneration(generation),
      m_maximumTrackedDatagrams(maximumTrackedDatagrams),
      m_plan(std::move(plan)),
      m_kernelSchedule(std::move(kernelSchedule))
{
}

::media::Result<MediaDatagramTransmitEvidenceCollector>
MediaDatagramTransmitEvidenceCollector::create(
    std::uint64_t generation,
    std::uint64_t maximumTrackedDatagrams,
    std::optional<MediaDatagramTransmitEvidencePlan> plan,
    std::optional<MediaDatagramTransmitKernelSchedulePlan> kernelSchedule,
    std::vector<MediaDatagramTransmitEvidenceEndpoint> endpoints)
{
    using ResultType =
        ::media::Result<MediaDatagramTransmitEvidenceCollector>;
    if (generation == 0 || maximumTrackedDatagrams == 0 ||
        (plan && plan->maximumCorrelationEntries < maximumTrackedDatagrams) ||
        maximumTrackedDatagrams >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)()) ||
        endpoints.empty() ||
        (kernelSchedule &&
         (kernelSchedule->authority.empty() ||
          kernelSchedule->maximumCorrelationEntries == 0 ||
          kernelSchedule->maximumCorrelationEntries < maximumTrackedDatagrams ||
          kernelSchedule->maximumRunDatagrams == 0 ||
          kernelSchedule->maximumRunDatagrams >
              static_cast<std::uint64_t>(
                  (std::numeric_limits<std::uint32_t>::max)()) + 1ULL ||
          kernelSchedule->maximumErrorQueueResidence <=
              MediaRunningTime::fromNanoseconds(0) ||
          kernelSchedule->maximumScheduleAheadNanoseconds == 0 ||
          kernelSchedule->maximumScheduleAheadNanoseconds >
              static_cast<std::uint64_t>(
                  (std::numeric_limits<std::int64_t>::max)())))) {
        return ResultType::failure(::media::ErrorInfo::invalidArgument(
            "invalid transmit evidence collector hard bounds"));
    }
    try {
        MediaDatagramTransmitEvidenceCollector collector(
            generation, maximumTrackedDatagrams, std::move(plan),
            std::move(kernelSchedule));
        if (collector.m_kernelSchedule) {
            auto residence = MediaRunningTime::fromNanoseconds(
                static_cast<std::int64_t>(collector.m_kernelSchedule->
                    maximumScheduleAheadNanoseconds)).checkedAdd(
                        collector.m_kernelSchedule->maximumErrorQueueResidence);
            if (!residence) {
                return ResultType::failure(::media::ErrorInfo::invalidArgument(
                    "SO_TXTIME correlation horizon is not representable"));
            }
            collector.m_launchCorrelationResidence = residence.value();
        }
        collector.m_entries.reserve(
            static_cast<std::size_t>(maximumTrackedDatagrams));
        collector.m_outstandingPlatformIdsScratch.reserve(
            static_cast<std::size_t>(maximumTrackedDatagrams));
        collector.m_expiredEvidenceIdsScratch.reserve(
            static_cast<std::size_t>(maximumTrackedDatagrams));
        collector.m_endpoints.reserve(endpoints.size());
        for (auto& endpoint : endpoints) {
            const auto timestampAvailability =
                endpoint.capabilities.timestampAvailability;
            const auto correlationMode =
                endpoint.capabilities.correlationMode;
            if (endpoint.endpointId == 0 || !endpoint.port ||
                endpoint.capabilities.zeroCopyEnabled ||
                (timestampAvailability !=
                     MediaDatagramTransmitTimestampAvailability::NotRequested &&
                 timestampAvailability !=
                     MediaDatagramTransmitTimestampAvailability::Available &&
                 timestampAvailability !=
                     MediaDatagramTransmitTimestampAvailability::Unavailable) ||
                (timestampAvailability ==
                     MediaDatagramTransmitTimestampAvailability::Available &&
                 (endpoint.capabilities.timestampSource ==
                     MediaDatagramTransmitTimestampSource::Unknown ||
                 endpoint.capabilities.timestampCounterFrequency == 0 ||
                 (correlationMode !=
                      MediaDatagramTransmitCorrelationMode::CallerSelectedUint32 &&
                  correlationMode !=
                      MediaDatagramTransmitCorrelationMode::KernelSequentialUint32))) ||
                (timestampAvailability !=
                     MediaDatagramTransmitTimestampAvailability::Available &&
                 (endpoint.capabilities.timestampSource !=
                      MediaDatagramTransmitTimestampSource::Unknown ||
                  endpoint.capabilities.timestampCounterFrequency != 0 ||
                  correlationMode != MediaDatagramTransmitCorrelationMode::None))) {
                return ResultType::failure(::media::ErrorInfo::invalidArgument(
                    "invalid transmit evidence endpoint capability"));
            }
            if (endpoint.capabilities.correlationMode ==
                    MediaDatagramTransmitCorrelationMode::KernelSequentialUint32 &&
                (!collector.m_plan ||
                 collector.m_plan->lastEvidenceId <
                     collector.m_plan->firstEvidenceId ||
                 collector.m_plan->lastEvidenceId -
                         collector.m_plan->firstEvidenceId >
                     static_cast<std::uint64_t>(
                         (std::numeric_limits<std::uint32_t>::max)()))) {
                return ResultType::failure(::media::ErrorInfo::invalidArgument(
                    "kernel timestamp correlation requires a uint32-bounded run budget"));
            }
            if (endpoint.capabilities.correlationMode ==
                    MediaDatagramTransmitCorrelationMode::CallerSelectedUint32 &&
                collector.m_plan &&
                collector.m_plan->lastEvidenceId >
                    (std::numeric_limits<std::uint32_t>::max)()) {
                return ResultType::failure(::media::ErrorInfo::invalidArgument(
                    "caller-selected timestamp ids exceed the uint32 planned run range"));
            }
            if (endpoint.capabilities.kernelTransmitTimeAvailable !=
                    collector.m_kernelSchedule.has_value() ||
                (collector.m_kernelSchedule && correlationMode ==
                    MediaDatagramTransmitCorrelationMode::CallerSelectedUint32)) {
                return ResultType::failure(::media::ErrorInfo::invalidArgument(
                    "kernel transmit-time capability differs from its typed plan"));
            }
            if (endpoint.capabilities.kernelTransmitTimeAvailable ||
                correlationMode == MediaDatagramTransmitCorrelationMode::KernelSequentialUint32)
                collector.m_hasErrorQueue = true;
            EndpointState state{
                endpoint.port, endpoint.capabilities, 0, 0, false, {}, {}};
            state.byPlatformId.reserve(
                static_cast<std::size_t>(maximumTrackedDatagrams));
            state.byLaunchTimeLowBits.reserve(
                static_cast<std::size_t>(maximumTrackedDatagrams));
            if (!collector.m_endpoints.emplace(
                    endpoint.endpointId, std::move(state)).second) {
                return ResultType::failure(::media::ErrorInfo::invalidArgument(
                    "duplicate transmit evidence endpoint"));
            }
        }
        return ResultType::success(std::move(collector));
    } catch (const std::bad_alloc&) {
        return ResultType::failure(::media::ErrorInfo::allocationFailed(
            "MediaDatagramTransmitEvidenceCollector"));
    }
}

::media::Status MediaDatagramTransmitEvidenceCollector::reserveBeforeSubmit(
    std::uint64_t endpointId,
    std::span<const std::uint64_t> evidenceIds,
    std::span<const std::optional<std::uint64_t>> launchTimes,
    MediaRunningTime submittedAt,
    std::vector<MediaDatagramTransmitEvidenceReservation>& reservations)
    noexcept
{
    reservations.clear();
    if (m_terminalFailure) return ::media::Status::failure(*m_terminalFailure);
    auto endpoint = m_endpoints.find(endpointId);
    if (endpoint == m_endpoints.end() || evidenceIds.empty() ||
        evidenceIds.size() != launchTimes.size() ||
        submittedAt.nanoseconds() < 0 ||
        (m_lastNow && submittedAt < *m_lastNow)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "invalid pre-submit evidence reservation"));
    }
    const bool canRequestTimestamp =
        endpoint->second.capabilities.timestampAvailability ==
            MediaDatagramTransmitTimestampAvailability::Available &&
        !endpoint->second.sequentialIdsUncertain;
    std::uint64_t previous = m_lastEvidenceId.value_or(0);
    std::uint64_t requiredTracking = 0;
    for (std::size_t index = 0; index < evidenceIds.size(); ++index) {
        const auto evidenceId = evidenceIds[index];
        if (launchTimes[index].has_value() != m_kernelSchedule.has_value()) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Datagram launch time differs from the active kernel schedule"));
        }
        if (evidenceId == 0 || evidenceId <= previous) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "evidence ids must be unique and increasing"));
        }
        previous = evidenceId;
        const bool observationRequested = m_plan &&
            evidenceId >= m_plan->firstEvidenceId &&
            evidenceId <= m_plan->lastEvidenceId;
        const bool timestampExpected = observationRequested && canRequestTimestamp;
        if (timestampExpected || launchTimes[index]) ++requiredTracking;
    }
    bool omitTimestampForReport = false;
    // A late caller-selected timestamp still occupies a slot on the socket.
    // Charge it against the same planner limit until the native read succeeds.
    if (requiredTracking >
        m_maximumTrackedDatagrams - m_entries.size() - m_retiredTimestampCount) {
        const bool hasLaunch = std::any_of(
            launchTimes.begin(), launchTimes.end(),
            [](const auto& value) { return value.has_value(); });
        if (hasLaunch || !m_plan ||
            m_plan->coverageGapPolicy ==
                MediaDatagramEvidenceCoverageGapPolicy::Fail) {
            return ::media::Status::failure(::media::ErrorInfo::wouldBlock(
                "transmit observation ledger is at its planner hard bound"));
        }
        omitTimestampForReport = true;
    }

    std::size_t processed = 0;
    try {
        auto nextId = endpoint->second.nextCorrelationId;
        for (std::size_t index = 0; index < evidenceIds.size(); ++index) {
            const bool observationRequested = m_plan &&
                evidenceIds[index] >= m_plan->firstEvidenceId &&
                evidenceIds[index] <= m_plan->lastEvidenceId;
            const bool trackTimestamp =
                observationRequested && canRequestTimestamp && !omitTimestampForReport;
            const bool track = trackTimestamp || launchTimes[index];
            std::optional<std::uint32_t> platformId;
            if (trackTimestamp) {
                if (nextId > (std::numeric_limits<std::uint32_t>::max)()) {
                    throw ::media::ErrorInfo::invalidArgument(
                        "socket timestamp correlation id range is exhausted");
                }
                platformId = static_cast<std::uint32_t>(nextId++);
                if (endpoint->second.byPlatformId.contains(*platformId)) {
                    throw ::media::ErrorInfo::invalidArgument(
                        "platform timestamp id conflicts with outstanding work");
                }
            }
            reservations.push_back(
                MediaDatagramTransmitEvidenceReservation{
                    evidenceIds[index], platformId, observationRequested});
            processed = index + 1;
            if (!track) continue;
            const auto launchLow = launchTimes[index]
                ? std::optional<std::uint32_t>(static_cast<std::uint32_t>(
                      *launchTimes[index]))
                : std::nullopt;
            if (launchLow &&
                endpoint->second.byLaunchTimeLowBits.contains(*launchLow)) {
                throw ::media::ErrorInfo::invalidArgument(
                    "SO_TXTIME launch id conflicts with outstanding work");
            }
            std::optional<MediaRunningTime> launchRetainUntil;
            if (launchLow) {
                auto retainUntil = submittedAt.checkedAdd(
                    *m_launchCorrelationResidence);
                if (!retainUntil) {
                    throw ::media::ErrorInfo::invalidArgument(
                        "SO_TXTIME correlation retention is not representable");
                }
                launchRetainUntil = retainUntil.value();
            }
            Entry entry{endpointId, evidenceIds[index], platformId.value_or(0),
                        launchLow, launchRetainUntil, submittedAt,
                        EntryState::Prepared,
                        trackTimestamp, false};
            m_entries.emplace(evidenceIds[index], std::move(entry));
            if (platformId) {
                endpoint->second.byPlatformId.emplace(
                    *platformId, evidenceIds[index]);
            }
            if (launchLow) {
                endpoint->second.byLaunchTimeLowBits.emplace(
                    *launchLow, evidenceIds[index]);
            }
        }
        m_lastEvidenceId = previous;
        m_lastNow = submittedAt;
        return ::media::Status::success();
    } catch (const ::media::ErrorInfo& error) {
        for (std::size_t index = 0; index < processed; ++index) {
            eraseEntry(evidenceIds[index]);
        }
        reservations.clear();
        return ::media::Status::failure(error);
    } catch (const std::bad_alloc&) {
        for (std::size_t index = 0; index < processed; ++index) {
            eraseEntry(evidenceIds[index]);
        }
        reservations.clear();
        return ::media::Status::failure(::media::ErrorInfo::allocationFailed(
            "pre-submit evidence reservation"));
    }
}

void MediaDatagramTransmitEvidenceCollector::markSubmittedPrefix(std::uint64_t endpointId,
    std::span<const MediaDatagramTransmitEvidenceReservation> reservations,
    std::uint64_t submittedPrefix) noexcept
{
    if (submittedPrefix > reservations.size()) return;
    auto& endpoint = m_endpoints.at(endpointId);
    for (std::uint64_t index = 0; index < submittedPrefix; ++index) {
        // Advance only for committed timestamp requests. An ambiguous
        // kernel sequence is retired separately on a blocked attempt.
        if (const auto id = reservations[index].platformCorrelationId)
            endpoint.nextCorrelationId = static_cast<std::uint64_t>(*id) + 1;
        if (reservations[index].observationRequested) {
            incrementCounter(m_telemetry.submitted);
        }
        const auto entry = m_entries.find(reservations[index].evidenceId);
        if (entry == m_entries.end()) {
            if (reservations[index].observationRequested) {
                incrementCounter(m_telemetry.timestampUntracked);
            }
            continue;
        }
        if (entry->second.state != EntryState::Prepared) continue;
        entry->second.state = EntryState::Submitted;
        if (entry->second.timestampExpected) {
            incrementCounter(m_telemetry.timestampTracked);
        } else if (m_plan) {
            incrementCounter(m_telemetry.timestampUntracked);
        }
    }
    m_telemetry.deliveryEvidenceProven = false;
}

::media::Status MediaDatagramTransmitEvidenceCollector::handleWouldBlock(
    std::uint64_t endpointId,
    std::span<MediaDatagramTransmitEvidenceReservation> reservations) noexcept
{
    auto& endpoint = m_endpoints.at(endpointId);
    if (endpoint.capabilities.correlationMode !=
            MediaDatagramTransmitCorrelationMode::KernelSequentialUint32 ||
        reservations.empty() || !reservations.front().platformCorrelationId)
        return ::media::Status::success();

    // Linux 5.10 can assign sk_tskey before a failed skb allocation. With
    // no accepted prefix we cannot prove whether the first ID was consumed.
    // Only the planner's Report policy permits retry without a timestamp.
    endpoint.sequentialIdsUncertain = true;
    auto status = coverageFailure(
        "blocked Datagram send left kernel timestamp IDs uncertain");
    if (!status) return status;
    for (auto& reservation : reservations) {
        if (!reservation.platformCorrelationId) continue;
        auto& entry = m_entries.at(reservation.evidenceId);
        retireTimestamp(endpoint, entry);
        reservation.platformCorrelationId.reset();
        if (!entry.launchTimeLowBits) eraseEntry(reservation.evidenceId);
    }
    return ::media::Status::success();
}

void MediaDatagramTransmitEvidenceCollector::cancelPrepared(
    std::span<const MediaDatagramTransmitEvidenceReservation> reservations,
    std::uint64_t firstIndex) noexcept
{
    for (std::uint64_t index = firstIndex; index < reservations.size(); ++index) {
        const auto entry = m_entries.find(reservations[index].evidenceId);
        if (entry != m_entries.end() &&
            entry->second.state == EntryState::Prepared) {
            eraseEntry(reservations[index].evidenceId);
        }
    }
}

::media::Status MediaDatagramTransmitEvidenceCollector::drainAvailable(
    MediaRunningTime now) noexcept
{
    if (m_terminalFailure) return ::media::Status::failure(*m_terminalFailure);
    if (now.nanoseconds() < 0 || (m_lastNow && now < *m_lastNow)) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "transmit evidence clock must be nonnegative"));
    }
    m_lastNow = now;
    if (m_entries.empty() && m_retiredTimestampCount == 0 && !m_hasErrorQueue) {
        m_telemetry.deliveryEvidenceProven = false;
        return ::media::Status::success();
    }
    for (auto& [endpointId, endpoint] : m_endpoints) {
        m_outstandingPlatformIdsScratch.clear();
        for (const auto& [platformId, evidenceId] : endpoint.byPlatformId) {
            if (evidenceId == EndpointState::retiredEvidenceId) {
                m_outstandingPlatformIdsScratch.push_back(platformId);
                continue;
            }
            const auto entry = m_entries.find(evidenceId);
            if (entry != m_entries.end() &&
                entry->second.state == EntryState::Submitted &&
                entry->second.timestampExpected &&
                !entry->second.timestampObserved) {
                m_outstandingPlatformIdsScratch.push_back(platformId);
            }
        }
        auto drained = endpoint.port->drainAvailableEvents(
            m_outstandingPlatformIdsScratch);
        if (!drained) {
            m_terminalFailure = drained.error();
            return ::media::Status::failure(*m_terminalFailure);
        }
        for (const auto& event : drained.value()) {
            auto ingested = ingestEvent(event, now);
            if (!ingested) return ingested;
        }
        (void)endpointId;
    }
    m_expiredEvidenceIdsScratch.clear();
    for (auto& [evidenceId, entry] : m_entries) {
            if (entry.state != EntryState::Submitted) continue;
            if (entry.timestampExpected && m_plan) {
                auto deadline = entry.submittedAt.checkedAdd(
                    m_plan->maximumDrainResidence);
                if (!deadline || now > deadline.value()) {
                    if (!entry.timestampObserved) {
                        incrementCounter(m_telemetry.lost);
                        auto status = coverageFailure(
                            "transmit timestamp evidence expired");
                        if (!status) return status;
                    }
                    retireTimestamp(m_endpoints.at(entry.endpointId), entry);
                }
            }
            if (entry.launchTimeLowBits &&
                entry.launchCorrelationRetainUntil &&
                now > *entry.launchCorrelationRetainUntil) {
                const auto endpoint = m_endpoints.find(entry.endpointId);
                if (endpoint != m_endpoints.end()) {
                    endpoint->second.byLaunchTimeLowBits.erase(
                        *entry.launchTimeLowBits);
                }
                entry.launchTimeLowBits.reset();
            }
            if (!entry.timestampExpected && !entry.launchTimeLowBits) {
                m_expiredEvidenceIdsScratch.push_back(evidenceId);
            }
    }
    for (const auto evidenceId : m_expiredEvidenceIdsScratch) {
        eraseEntry(evidenceId);
    }
    m_telemetry.deliveryEvidenceProven = false;
    return ::media::Status::success();
}

MediaDatagramTransmitEvidenceTelemetry MediaDatagramTransmitEvidenceCollector::telemetry() const noexcept
{
    auto snapshot = m_telemetry;
    snapshot.retiredPending = m_retiredTimestampCount;
    snapshot.sequentialIdsUncertain = std::any_of(
        m_endpoints.begin(), m_endpoints.end(),
        [](const auto& endpoint) { return endpoint.second.sequentialIdsUncertain; });
    snapshot.transmitTimestampCoverageComplete =
        snapshot.submitted != 0 &&
        snapshot.timestampTracked == snapshot.submitted &&
        snapshot.observed == snapshot.submitted &&
        snapshot.late == 0 && snapshot.lost == 0 &&
        snapshot.duplicate == 0 && snapshot.crossGeneration == 0 &&
        snapshot.unmatched == 0 && !snapshot.counterSaturated &&
        !snapshot.sequentialIdsUncertain;
    return snapshot;
}

::media::Status MediaDatagramTransmitEvidenceCollector::beginNextGeneration() noexcept
{
    if (m_terminalFailure) return ::media::Status::failure(*m_terminalFailure);
    if (!m_entries.empty() || m_kernelSchedule)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Datagram evidence transition requires settled userspace submissions"));
    // The service ledger restarts its sequence, but the port and its timestamp
    // ID space remain live. A late event cannot attach to a new reservation.
    for (auto& [id, endpoint] : m_endpoints) {
        endpoint.generationFirstId = endpoint.nextCorrelationId;
    }
    m_lastEvidenceId.reset();
    m_telemetry = {};
    return ::media::Status::success();
}

::media::Status MediaDatagramTransmitEvidenceCollector::settleGeneration(
    MediaRunningTime now) noexcept
{
    auto drained = drainAvailable(now);
    if (!drained) return drained;
    m_expiredEvidenceIdsScratch.clear();
    for (const auto& [evidenceId, entry] : m_entries) {
            if (entry.state == EntryState::Submitted &&
                entry.timestampExpected && !entry.timestampObserved) {
                incrementCounter(m_telemetry.lost);
            }
            m_expiredEvidenceIdsScratch.push_back(evidenceId);
    }
    for (const auto evidenceId : m_expiredEvidenceIdsScratch) {
        eraseEntry(evidenceId);
    }
    if (m_plan && m_telemetry.lost != 0 &&
        m_plan->coverageGapPolicy ==
            MediaDatagramEvidenceCoverageGapPolicy::Fail) {
        return coverageFailure("transmit timestamp evidence missing at close");
    }
    m_telemetry.deliveryEvidenceProven = false;
    return ::media::Status::success();
}

::media::Status MediaDatagramTransmitEvidenceCollector::ingestEvent(
    const MediaDatagramTransmitPlatformEvent& event,
    MediaRunningTime now) noexcept
{
    if (event.generation != m_socketGeneration) {
        incrementCounter(m_telemetry.crossGeneration);
        return coverageFailure("cross-generation transmit platform event");
    }
    const auto endpoint = m_endpoints.find(event.endpointId);
    if (endpoint == m_endpoints.end()) {
        incrementCounter(m_telemetry.unmatched);
        return coverageFailure("unknown endpoint transmit platform event");
    }
    if (event.kind == MediaDatagramTransmitPlatformEventKind::Timestamp) {
        if (event.timestampSource !=
                endpoint->second.capabilities.timestampSource ||
            event.rawTimestampFrequency !=
                endpoint->second.capabilities.timestampCounterFrequency ||
            event.rawTimestampFrequency == 0) {
            m_terminalFailure = ::media::ErrorInfo::ioFailure(
                "transmit timestamp clock metadata changed at runtime");
            return ::media::Status::failure(*m_terminalFailure);
        }
        // MSG_ERRQUEUE can deliver a prior generation's timestamp on the
        // same socket. Its monotonically allocated ID cannot match new work.
        if (endpoint->second.capabilities.correlationMode ==
                MediaDatagramTransmitCorrelationMode::KernelSequentialUint32 &&
            event.platformCorrelationId < endpoint->second.generationFirstId) {
            incrementCounter(m_telemetry.retiredDrained);
            return ::media::Status::success();
        }
        const auto mapped = endpoint->second.byPlatformId.find(
            event.platformCorrelationId);
        if (mapped == endpoint->second.byPlatformId.end()) {
            incrementCounter(m_telemetry.unmatched);
            return coverageFailure("unmatched transmit timestamp event");
        }
        if (mapped->second == EndpointState::retiredEvidenceId) {
            endpoint->second.byPlatformId.erase(mapped);
            --m_retiredTimestampCount;
            incrementCounter(m_telemetry.retiredDrained);
            return ::media::Status::success();
        }
        const auto entry = m_entries.find(mapped->second);
        if (entry == m_entries.end() ||
            entry->second.state != EntryState::Submitted) {
            incrementCounter(m_telemetry.unmatched);
            return coverageFailure("timestamp arrived before submit commit");
        }
        if (entry->second.timestampObserved) {
            incrementCounter(m_telemetry.duplicate);
            return coverageFailure("duplicate transmit timestamp event");
        }
        auto deadline = entry->second.submittedAt.checkedAdd(
            m_plan->maximumDrainResidence);
        if (!deadline || now > deadline.value()) {
            incrementCounter(m_telemetry.late);
            auto status = coverageFailure("late transmit timestamp event");
            if (!status) return status;
        }
        entry->second.timestampObserved = true;
        incrementCounter(m_telemetry.observed);
        m_telemetry.lastTimestampSource = event.timestampSource;
        m_telemetry.lastRawTimestampCounter = event.rawTimestampCounter;
        m_telemetry.lastRawTimestampFrequency = event.rawTimestampFrequency;
        return ::media::Status::success();
    }

    const auto mapped = endpoint->second.byLaunchTimeLowBits.find(
        event.launchTimeLowBits);
    if (mapped == endpoint->second.byLaunchTimeLowBits.end()) {
        m_terminalFailure = ::media::ErrorInfo::ioFailure(
            "SO_TXTIME error is not correlated to submitted work");
        return ::media::Status::failure(*m_terminalFailure);
    }
    const auto entry = m_entries.find(mapped->second);
    if (entry == m_entries.end() || entry->second.state != EntryState::Submitted) {
        m_terminalFailure = ::media::ErrorInfo::ioFailure(
            "SO_TXTIME error arrived for unsubmitted work");
        return ::media::Status::failure(*m_terminalFailure);
    }
    if (event.kind == MediaDatagramTransmitPlatformEventKind::TxTimeMissed) {
        incrementCounter(m_telemetry.txTimeMissed);
    } else if (event.kind ==
               MediaDatagramTransmitPlatformEventKind::TxTimeInvalid) {
        incrementCounter(m_telemetry.txTimeInvalid);
    } else {
        m_terminalFailure = ::media::ErrorInfo::ioFailure(
            "unknown SO_TXTIME error kind");
        return ::media::Status::failure(*m_terminalFailure);
    }
    m_terminalFailure = ::media::ErrorInfo::ioFailure(
        "kernel rejected or missed scheduled Datagram launch");
    return ::media::Status::failure(*m_terminalFailure);
}

void MediaDatagramTransmitEvidenceCollector::retireTimestamp(
    EndpointState& endpoint, Entry& entry) noexcept
{
    const auto mapped = endpoint.byPlatformId.find(entry.platformCorrelationId);
    if (mapped != endpoint.byPlatformId.end()) {
        // With SIO_GET_TX_TIMESTAMP the only way to remove a late timestamp
        // is to keep polling its ID. Reuse the existing map node, never the ID.
        if (entry.state == EntryState::Submitted && !entry.timestampObserved &&
            endpoint.capabilities.correlationMode ==
                MediaDatagramTransmitCorrelationMode::CallerSelectedUint32) {
            mapped->second = EndpointState::retiredEvidenceId;
            ++m_retiredTimestampCount;
        } else {
            endpoint.byPlatformId.erase(mapped);
        }
    }
    entry.timestampExpected = false;
}

void MediaDatagramTransmitEvidenceCollector::eraseEntry(
    std::uint64_t evidenceId) noexcept
{
    const auto entry = m_entries.find(evidenceId);
    if (entry == m_entries.end()) return;
    const auto endpoint = m_endpoints.find(entry->second.endpointId);
    if (endpoint != m_endpoints.end()) {
        if (entry->second.timestampExpected) {
            retireTimestamp(endpoint->second, entry->second);
        }
        if (entry->second.launchTimeLowBits) {
            endpoint->second.byLaunchTimeLowBits.erase(
                *entry->second.launchTimeLowBits);
        }
    }
    m_entries.erase(entry);
}

void MediaDatagramTransmitEvidenceCollector::incrementCounter(
    std::uint64_t& counter) noexcept
{
    if (counter == (std::numeric_limits<std::uint64_t>::max)()) {
        m_telemetry.counterSaturated = true;
        return;
    }
    ++counter;
}

::media::Status MediaDatagramTransmitEvidenceCollector::coverageFailure(
    const char* message) noexcept
{
    if (m_plan && m_plan->coverageGapPolicy ==
                      MediaDatagramEvidenceCoverageGapPolicy::Fail) {
        m_terminalFailure = ::media::ErrorInfo::ioFailure(message);
        return ::media::Status::failure(*m_terminalFailure);
    }
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
