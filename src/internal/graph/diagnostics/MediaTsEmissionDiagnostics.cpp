#include "internal/graph/diagnostics/MediaTsEmissionDiagnostics.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"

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
    mediaGraphDiagnosticLog(
        stage == "final"
            ? MediaGraphDiagnosticLevel::Summary
            : MediaGraphDiagnosticLevel::Flow,
        MediaGraphDiagnosticPhase::RuntimeNode,
        out.str());
}

} // namespace media::ffmpeg::graph
