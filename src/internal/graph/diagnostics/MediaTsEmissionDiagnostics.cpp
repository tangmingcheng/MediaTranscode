#include "internal/graph/diagnostics/MediaTsEmissionDiagnostics.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/diagnostics/MediaTsPrefixCommitObservation.h"
#include "internal/graph/planner/realtime/MediaTsAcceptedWorkService.h"
#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"

#include <algorithm>
#include <limits>
#include <sstream>

namespace media::ffmpeg::graph {
namespace {

template <typename Value>
void saturatingAdd(Value& target, Value added) noexcept
{
    const Value maximum = (std::numeric_limits<Value>::max)();
    target = target > maximum - added ? maximum : target + added;
}

} // namespace

void MediaTsEmissionDiagnostics::recordPendingBytes(
    std::size_t bytes) noexcept
{
    m_snapshot.pendingBytes = bytes;
    m_snapshot.peakPendingBytes =
        (std::max)(m_snapshot.peakPendingBytes, bytes);
}

void MediaTsEmissionDiagnostics::recordAccessUnitDecision(
    const MediaTsAccessUnitEmissionDecision& decision) noexcept
{
    saturatingAdd(m_snapshot.accessUnits, std::uint64_t{1});
    if (decision.disposition == MediaTsAccessUnitDisposition::ExpiredBeforePublication)
        saturatingAdd(m_snapshot.expiredUnpublishedAccessUnits, std::uint64_t{1});
    if (decision.disposition == MediaTsAccessUnitDisposition::OversizedVideo)
        saturatingAdd(m_snapshot.oversizedVideoAccessUnits, std::uint64_t{1});
    if (decision.disposition == MediaTsAccessUnitDisposition::MissingVideoReference)
        saturatingAdd(m_snapshot.missingReferenceAccessUnits, std::uint64_t{1});
    m_snapshot.currentSchedulingDebtNanoseconds =
        (std::max)(decision.schedulingDebt.nanoseconds(), std::int64_t{0});
    m_snapshot.maximumSchedulingDebtNanoseconds = (std::max)(
        m_snapshot.maximumSchedulingDebtNanoseconds,
        m_snapshot.currentSchedulingDebtNanoseconds);
}

void MediaTsEmissionDiagnostics::recordAccessUnitReady(
    MediaRunningTime ready,
    MediaRunningTime emit,
    MediaRunningTime dispatch) noexcept
{
    const auto afterEmit = ready.checkedSubtract(emit);
    const auto afterDispatch = ready.checkedSubtract(dispatch);
    if (!afterEmit || !afterDispatch ||
        afterEmit.value().nanoseconds() <=
            m_snapshot.maximumMuxInputAfterEmitNanoseconds) {
        return;
    }
    m_snapshot.maximumMuxInputAfterEmitNanoseconds =
        afterEmit.value().nanoseconds();
    m_snapshot.maximumMuxInputAfterDispatchNanoseconds =
        afterDispatch.value().nanoseconds();
    m_snapshot.worstMuxInputReadyNanoseconds = ready.nanoseconds();
    m_snapshot.worstMuxInputEmitNanoseconds = emit.nanoseconds();
    m_snapshot.worstMuxInputDispatchNanoseconds = dispatch.nanoseconds();
}

void MediaTsEmissionDiagnostics::recordProtocolBatchProduced(
    MediaRunningTime produced,
    MediaRunningTime release,
    MediaRunningTime deadline,
    std::uint64_t datagrams,
    std::uint64_t tsPayloadBytes) noexcept
{
    // Publication is not physical submission. Count every handed-off batch,
    // including those produced before their release, independently of maxima.
    saturatingAdd(m_snapshot.producedDatagrams, datagrams);
    saturatingAdd(m_snapshot.producedTsPayloadBytes, tsPayloadBytes);
    const auto afterRelease = produced.checkedSubtract(release);
    if (!afterRelease ||
        afterRelease.value().nanoseconds() <=
            m_snapshot.maximumProtocolBatchProducedAfterReleaseNanoseconds) {
        return;
    }
    m_snapshot.maximumProtocolBatchProducedAfterReleaseNanoseconds =
        afterRelease.value().nanoseconds();
    m_snapshot.worstProtocolBatchProducedNanoseconds = produced.nanoseconds();
    m_snapshot.worstProtocolBatchReleaseNanoseconds = release.nanoseconds();
    m_snapshot.worstProtocolBatchDeadlineNanoseconds = deadline.nanoseconds();
    m_snapshot.worstProtocolBatchDatagrams = datagrams;
}

void MediaTsEmissionDiagnostics::recordInsufficientVideoWindow() noexcept
{
    saturatingAdd(m_snapshot.insufficientWindowVideoAccessUnits, std::uint64_t{1});
    m_snapshot.currentSchedulingDebtNanoseconds = 0;
}

void MediaTsEmissionDiagnostics::recordVideoWindow(const MediaTsUnpublishedTail& tail,
    MediaRunningTime observedNow, std::uint64_t sequence, const MediaTsPrefixCommitObservation& commits,
    const MediaTsPrefixServicePlan& service) noexcept
{
    // Observe a final rejection or a successfully prepared prefix, never a
    // retry. Compare against the original AU deadline, never a
    // projected queue delay, a maintenance boundary or the pacing target.
    if (!commits.completed) m_videoStart.reset();
    if ((m_firstAtStart && m_firstDuringEmission) ||
        !mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) return;
    try {
        const auto minimum = service.minimumMediaDuration(tail.payloadBytes);
        const auto available = tail.deadline.checkedSubtract((std::max)(observedNow, tail.release));
        if (!minimum || !available) {
            m_budgetTraceIncomplete = true;
            return;
        }
        const TailSample sample{observedNow, tail.release, minimum.value(), tail.payloadBytes};
        if (!commits.completed) m_videoStart.emplace(VideoStart{sequence, tail.deadline, sample,
            minimum.value() <= available.value()});
        if (!m_videoStart || m_videoStart->sequence != sequence || m_videoStart->deadline != tail.deadline) {
            m_budgetTraceIncomplete = true;
            return;
        }
        if (minimum.value() <= available.value()) return;
        auto& first = commits.completed ? m_firstDuringEmission : m_firstAtStart;
        // A frame that never fit is not a second, mid-emission crossing.
        if (first || (commits.completed && !m_videoStart->initiallyFeasible)) return;
        first.emplace(BudgetMiss{*m_videoStart, sample, commits.completed, commits.publishToCommitTotal,
            commits.commitToResumeTotal, commits.incomplete || commits.samples != commits.completed});
    } catch (...) {
        m_budgetTraceIncomplete = true;
    }
}

void MediaTsEmissionDiagnostics::recordAccessUnitCompleted() noexcept
{
    m_snapshot.currentSchedulingDebtNanoseconds = 0;
}

const MediaTsEmissionSnapshot&
MediaTsEmissionDiagnostics::snapshot() const noexcept
{
    return m_snapshot;
}

void MediaTsEmissionDiagnostics::logPlan(
    const MediaTsDatagramEmissionPlan& plan,
    std::uint64_t generation) const
{
    std::ostringstream out;
    out << "mpegts_emission_plan generation=" << generation
        << " mode=canonical_access_unit_window"
        << " access_unit_window_ns="
        << plan.accessUnitWindow().nanoseconds()
        << " video_initial_service_window_ns="
        << plan.videoInitialServiceWindow().nanoseconds()
        << " audio_initial_service_window_ns="
        << (plan.audioInitialServiceWindow()
                ? plan.audioInitialServiceWindow()->nanoseconds()
                : 0)
        << " packet_size_bytes=" << plan.packetSizeBytes()
        << " maximum_payload_bytes=" << plan.maximumPayloadBytes()
        << " per_datagram_overhead_bytes="
        << plan.perDatagramOverheadBytes();
    mediaGraphDiagnosticLog(
        MediaGraphDiagnosticLevel::State,
        MediaGraphDiagnosticPhase::RuntimeNode,
        out.str());
}

void MediaTsEmissionDiagnostics::logSnapshot(
    std::string_view stage,
    std::string_view exitReason,
    std::uint64_t generation) const
{
    std::ostringstream out;
    out << "mpegts_emission stage=" << stage
        << " generation=" << generation
        << " produced_datagrams=" << m_snapshot.producedDatagrams
        << " produced_ts_payload_bytes=" << m_snapshot.producedTsPayloadBytes
        << " pending_bytes=" << m_snapshot.pendingBytes
        << " peak_pending_bytes=" << m_snapshot.peakPendingBytes
        << " access_units=" << m_snapshot.accessUnits
        << " missing_reference_access_units=" << m_snapshot.missingReferenceAccessUnits
        << " oversized_video_access_units=" << m_snapshot.oversizedVideoAccessUnits
        << " insufficient_window_video_access_units=" << m_snapshot.insufficientWindowVideoAccessUnits
        << " expired_unpublished_access_units=" << m_snapshot.expiredUnpublishedAccessUnits
        << " current_scheduling_debt_ns="
        << m_snapshot.currentSchedulingDebtNanoseconds
        << " maximum_scheduling_debt_ns="
        << m_snapshot.maximumSchedulingDebtNanoseconds
        << " maximum_mux_input_after_emit_ns="
        << m_snapshot.maximumMuxInputAfterEmitNanoseconds
        << " maximum_mux_input_after_dispatch_ns="
        << m_snapshot.maximumMuxInputAfterDispatchNanoseconds
        << " worst_mux_input_ready_ns="
        << m_snapshot.worstMuxInputReadyNanoseconds
        << " worst_mux_input_emit_ns="
        << m_snapshot.worstMuxInputEmitNanoseconds
        << " worst_mux_input_dispatch_ns="
        << m_snapshot.worstMuxInputDispatchNanoseconds
        << " maximum_protocol_batch_produced_after_release_ns="
        << m_snapshot.maximumProtocolBatchProducedAfterReleaseNanoseconds
        << " worst_protocol_batch_produced_ns="
        << m_snapshot.worstProtocolBatchProducedNanoseconds
        << " worst_protocol_batch_release_ns="
        << m_snapshot.worstProtocolBatchReleaseNanoseconds
        << " worst_protocol_batch_deadline_ns="
        << m_snapshot.worstProtocolBatchDeadlineNanoseconds
        << " worst_protocol_batch_datagrams="
        << m_snapshot.worstProtocolBatchDatagrams
        << " exit_reason=" << exitReason;
    if (stage == "final") {
        const auto append = [&](const char* key, const std::optional<BudgetMiss>& miss) {
            if (!miss) return;
            const auto& start = miss->start;
            out << " " << key << "_sequence=" << start.sequence
                << " " << key << "_deadline_ns=" << start.deadline.nanoseconds()
                << " " << key << "_initial_observation_ns=" << start.sample.observed.nanoseconds()
                << " " << key << "_initial_release_ns=" << start.sample.release.nanoseconds()
                << " " << key << "_initial_minimum_ns=" << start.sample.minimum.nanoseconds()
                << " " << key << "_initial_bytes=" << start.sample.bytes
                << " " << key << "_observation_ns=" << miss->remaining.observed.nanoseconds()
                << " " << key << "_release_ns=" << miss->remaining.release.nanoseconds()
                << " " << key << "_minimum_ns=" << miss->remaining.minimum.nanoseconds()
                << " " << key << "_bytes=" << miss->remaining.bytes
                << " " << key << "_completed_prefixes=" << miss->completedPrefixes
                << " " << key << "_publish_to_commit_ns=" << miss->publishToCommitNs
                << " " << key << "_commit_to_resume_ns=" << miss->commitToResumeNs
                << " " << key << "_incomplete=" << miss->incomplete;
        };
        append("first_video_start_miss", m_firstAtStart);
        append("first_video_tail_miss", m_firstDuringEmission);
        if (m_budgetTraceIncomplete) out << " video_budget_trace_incomplete=1";
    }
    mediaGraphDiagnosticLog(
        stage == "final"
            ? MediaGraphDiagnosticLevel::Summary
            : MediaGraphDiagnosticLevel::Flow,
        MediaGraphDiagnosticPhase::RuntimeNode,
        out.str());
}

} // namespace media::ffmpeg::graph
