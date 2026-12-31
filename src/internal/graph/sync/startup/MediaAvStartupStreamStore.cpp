#include "internal/graph/sync/startup/MediaAvStartupStreamStore.h"

#include <algorithm>

#include <utility>

namespace media::ffmpeg::graph {
namespace {

MediaAvStartupUnitId idOf(const MediaAvStartupAccessUnit& unit) noexcept
{
    return {unit.stream, unit.generation, unit.sequence};
}

} // namespace

MediaAvStartupStreamStore::MediaAvStartupStreamStore(
    MediaRunningTime maximumGap,
    MediaAvStartupIndexStoragePlan indexStorage, MediaLineageAllocationScope allocation)
    : m_allocation(std::move(allocation)), m_indexStorage(std::move(indexStorage)),
      m_arrivalResource(m_indexStorage, MediaAvStartupIndexClass::Arrival,
          *MediaLineageAllocator<std::byte>{m_allocation}.resource()),
      m_presentationResource(m_indexStorage, MediaAvStartupIndexClass::Presentation,
          *MediaLineageAllocator<std::byte>{m_allocation}.resource()),
      m_coverageResource(m_indexStorage, MediaAvStartupIndexClass::Coverage,
          *MediaLineageAllocator<std::byte>{m_allocation}.resource()),
      m_pendingResource(m_indexStorage, MediaAvStartupIndexClass::Pending,
          *MediaLineageAllocator<std::byte>{m_allocation}.resource()),
      m_snapshot(m_indexStorage.capacity, *MediaLineageAllocator<std::byte>{m_allocation}.resource()),
      m_maximumGap(maximumGap), m_readiness(m_indexStorage.readiness),
      m_arrival(&m_arrivalResource),
      m_presentation(&m_presentationResource), m_coverage(&m_coverageResource)
{
}

bool MediaAvStartupStreamStore::empty() const noexcept { return m_arrival.empty(); }
bool MediaAvStartupStreamStore::hasKeyFrame() const noexcept
{
    for (const auto& record : m_arrival) {
        if (record.unit.keyFrame) return true;
    }
    return false;
}

std::size_t MediaAvStartupStreamStore::size() const noexcept { return m_arrival.size(); }
std::uint64_t MediaAvStartupStreamStore::backSequence() const noexcept
{
    return m_arrival.back().unit.sequence;
}

::media::Result<bool> MediaAvStartupStreamStore::append(
    MediaAvStartupAccessUnit unit)
try
{
    if (!unit.presentationTime)
        return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
            "Startup store requires a mapped presentation"));
    std::optional<Interval> interval;
    const auto* coded = std::get_if<MediaVideoAccessUnitPoint>(&unit.timing);
    if ((m_readiness == MediaVideoStartupReadiness::AccessUnitPresentationSpan) != (coded != nullptr))
        return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
            "Startup coded point differs from planned readiness"));
    if (m_readiness == MediaVideoStartupReadiness::IntervalCoverage) {
        const auto* duration = std::get_if<MediaRunningTime>(&unit.timing);
        if (!duration || duration->nanoseconds() <= 0)
            return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
                "Interval startup store requires positive duration"));
        auto end = unit.presentationTime->checkedAdd(*duration);
        if (!end) return ::media::Result<bool>::failure(end.error());
        auto expanded = end.value().checkedAdd(m_maximumGap);
        if (!expanded) return ::media::Result<bool>::failure(expanded.error());
        interval = Interval{end.value(), expanded.value()};
    } else if (coded) {
        // The frontier is the last real point, never PTS plus a guessed duration.
        auto expanded = unit.presentationTime->checkedAdd(m_maximumGap);
        if (!expanded) return ::media::Result<bool>::failure(expanded.error());
        interval = Interval{*unit.presentationTime, expanded.value()};
    } else if (m_readiness == MediaVideoStartupReadiness::DecodedPresentationSpan) {
        if (!std::holds_alternative<MediaAvStartupDisplayPoint>(unit.timing) ||
            (!m_arrival.empty() &&
                (*unit.presentationTime < *m_arrival.back().unit.presentationTime ||
                 unit.generation != m_arrival.back().unit.generation ||
                 unit.sequence <= m_arrival.back().unit.sequence)))
            return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
                "Display startup store requires ordered points from one generation"));
    } else {
        return ::media::Result<bool>::failure(::media::ErrorInfo::invalidArgument(
            "Startup store has no planned readiness"));
    }
    const auto* skip = coded && *coded == MediaVideoAccessUnitPoint::Rasl ? m_latestRandomAccess : nullptr;
    m_arrival.push_back({std::move(unit), m_nextOrdinal++, interval, skip});
    auto iterator = std::prev(m_arrival.end());
    const auto& stored = iterator->unit;
    const PresentationKey key{stored.presentationTime->nanoseconds(),
                              stored.generation, stored.sequence};
    if (!m_presentation.emplace(key, iterator).second) {
        m_arrival.pop_back();
        return ::media::Result<bool>::success(false);
    }
    const Record* appended = &*iterator;
    if (appended->interval) {
        const auto* point = std::get_if<MediaVideoAccessUnitPoint>(&stored.timing);
        if (point && *point == MediaVideoAccessUnitPoint::Recovery) m_coverage.clear();
        for (auto& [candidate, state] : m_coverage) {
            if (&candidate->unit != skip) applyInterval(state, *appended);
        }
        if (point && !stored.keyFrame) return ::media::Result<bool>::success(true);
        if (point) m_latestRandomAccess = &stored;
        m_coverage.emplace(appended, CoverageState{
            *stored.presentationTime, appended->interval->end,
            appended->interval->expandedEnd,
            Pending{&m_pendingResource}});
    }
    return ::media::Result<bool>::success(true);
} catch (const std::bad_alloc&) {
    return ::media::Result<bool>::failure(
        ::media::ErrorInfo::allocationFailed("Startup indexed storage allocation failed"));
}

void MediaAvStartupStreamStore::applyInterval(
    CoverageState& state,
    const Record& interval)
{
    ++m_cumulativeCoverageWork.coverageOperations;
    if (interval.interval->end <= state.anchorStart) return;
    if (*interval.unit.presentationTime <= state.reachableThrough) {
        if (interval.interval->end > state.frontier) {
            state.frontier = interval.interval->end;
            state.reachableThrough = interval.interval->expandedEnd;
            promoteReachable(state);
        }
        return;
    }
    const PresentationKey key{interval.unit.presentationTime->nanoseconds(),
                              interval.unit.generation, interval.unit.sequence};
    state.pending.emplace(key, &interval);
    ++m_cumulativeCoverageWork.orderedIndexMutations;
}

void MediaAvStartupStreamStore::promoteReachable(CoverageState& state)
{
    while (!state.pending.empty()) {
        auto first = state.pending.begin();
        const Record* interval = first->second;
        if (*interval->unit.presentationTime > state.reachableThrough) break;
        state.pending.erase(first);
        ++m_cumulativeCoverageWork.orderedIndexMutations;
        ++m_cumulativeCoverageWork.coverageOperations;
        if (interval->interval->end > state.frontier) {
            state.frontier = interval->interval->end;
            state.reachableThrough = interval->interval->expandedEnd;
        }
    }
}

MediaAvStartupPresentationSnapshot
MediaAvStartupStreamStore::presentationSnapshot()
{
    m_snapshot.clear();
    for (const auto& [key, iterator] : m_presentation) {
        (void)key;
        if (m_readiness == MediaVideoStartupReadiness::DecodedPresentationSpan) {
            m_snapshot.push_back({&iterator->unit, iterator->arrivalOrdinal,
                MediaAvStartupDisplayFrontier{*m_arrival.back().unit.presentationTime}});
        } else {
            const auto coverage = m_coverage.find(&*iterator);
            if (m_readiness == MediaVideoStartupReadiness::AccessUnitPresentationSpan) {
                const bool eligible = coverage != m_coverage.end();
                m_snapshot.push_back({&iterator->unit, iterator->arrivalOrdinal,
                    MediaAvStartupAccessUnitFrontier{
                        eligible ? coverage->second.frontier : *iterator->unit.presentationTime, eligible}});
            } else {
                m_snapshot.push_back({&iterator->unit, iterator->arrivalOrdinal,
                    MediaAvStartupIntervalFrontier{coverage->second.frontier}});
            }
        }
    }
    return m_snapshot.view();
}

void MediaAvStartupStreamStore::appendIds(MediaAvStartupIds& output) const
{
    for (const auto& record : m_arrival) output.push_back(idOf(record.unit));
}

::media::Result<std::size_t> MediaAvStartupStreamStore::discardCount(
    const MediaAvStartupAccessUnit* selected, MediaAvStartupSelectionWork& work) const
{
    std::size_t count = 0;
    bool found = false;
    for (const auto& record : m_arrival) {
        ++work.releaseUnitsVisited;
        if (&record.unit == selected) found = true;
        if (selected && record.discard(selected)) ++count;
    }
    if (!found) return ::media::Result<std::size_t>::failure(::media::ErrorInfo::invalidArgument(
        "Startup selected unit is absent from arrival storage"));
    return ::media::Result<std::size_t>::success(count);
}

void MediaAvStartupStreamStore::partition(
    const MediaAvStartupAccessUnit* selected, std::uint32_t firstTrim,
    MediaAvStartupIds& purged, MediaAvStartupSelections& output,
    MediaRunningTime& earliestPresentation, MediaAvStartupSelectionWork& work) const
{
    for (const auto& record : m_arrival) {
        ++work.releaseUnitsVisited;
        if (record.discard(selected)) {
            purged.push_back(idOf(record.unit));
            continue;
        }
        const auto trim = &record.unit == selected ? firstTrim : 0;
        if (trim == 0)
            earliestPresentation = (std::min)(earliestPresentation, *record.unit.presentationTime);
        output.push_back({idOf(record.unit), trim});
    }
}

bool MediaAvStartupStreamStore::startsAtLatestRandomAccess(
    const MediaAvStartupAccessUnit* selected) const noexcept
{
    return m_latestRandomAccess && selected == m_latestRandomAccess;
}

void MediaAvStartupStreamStore::clear() noexcept
{
    m_snapshot.clear();
    m_coverage.clear();
    m_presentation.clear();
    m_latestRandomAccess = nullptr;
    m_arrival.clear();
    m_nextOrdinal = 0;
    m_cumulativeCoverageWork = {};
}

const MediaAvStartupSelectionWork&
MediaAvStartupStreamStore::cumulativeCoverageWork() const noexcept
{
    return m_cumulativeCoverageWork;
}

} // namespace media::ffmpeg::graph
