#include "MediaPresentationLatency.h"
#include "MediaGraphDiagnostics.h"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace media::ffmpeg::graph {

void MediaPresentationLatency::reset()
{
    std::lock_guard lock(m_mutex);
    m_sample = {};
}

void MediaPresentationLatency::observe(std::optional<std::int64_t> receivedAtNs,
    std::int64_t atSinkNs, const MediaPresentationReceipt& receipt)
{
    std::lock_guard lock(m_mutex);
    ++m_sample.attempts;
    if (receipt.acceptedAtNs) ++m_sample.accepted;
    if (!receivedAtNs) return;
    if (*receivedAtNs <= 0 || atSinkNs < *receivedAtNs) {
        ++m_sample.invalidTime;
        return;
    }
    const auto toSink = atSinkNs - *receivedAtNs;
    ++m_sample.received;
    m_sample.meanToSinkNs += (static_cast<double>(toSink) - m_sample.meanToSinkNs) /
        static_cast<double>(m_sample.received);
    m_sample.maxToSinkNs = (std::max)(m_sample.maxToSinkNs, toSink);
    if (!receipt.acceptedAtNs) return;
    if (*receipt.acceptedAtNs < atSinkNs) {
        ++m_sample.invalidTime;
        return;
    }
    m_sample.toPlatform.record(*receipt.acceptedAtNs - *receivedAtNs);
}

void MediaPresentationLatency::observeSealedDrop(std::int64_t lagNs)
{
    std::lock_guard lock(m_mutex);
    ++m_sample.sealedDrops;
    m_sample.maximumSealedLagNs = (std::max)(m_sample.maximumSealedLagNs, lagNs);
}

void MediaPresentationLatency::report(std::string_view port, std::string_view stage) const noexcept
try {
    const auto data = [&] {
        std::lock_guard lock(m_mutex);
        return m_sample;
    }();
    const auto& latency = data.toPlatform;
    std::ostringstream out;
    out << std::fixed << std::setprecision(0)
        << "presentation_latency stage=" << stage << " port_id=" << port
        << " attempts=" << data.attempts
        << " sink_samples=" << data.received
        << " sink_unmeasured=" << data.attempts - data.received
        << " invalid_time=" << data.invalidTime;
    if (data.received)
        out << " sink_mean_ns=" << data.meanToSinkNs << " sink_max_ns=" << data.maxToSinkNs;
    out << " platform_accepts=" << data.accepted
        << " latency_samples=" << latency.samples()
        << " accepted_unmeasured=" << data.accepted - latency.samples();
    if (latency.samples()) {
        out << " mean_ns=" << latency.meanNs()
            << " p50_upper_ns=" << latency.percentileUpperNs<50>()
            << " p95_upper_ns=" << latency.percentileUpperNs<95>()
            << " p99_upper_ns=" << latency.percentileUpperNs<99>()
            << " max_ns=" << latency.maxNs();
    }
    out << " sealed_drops=" << data.sealedDrops;
    if (data.sealedDrops) out << " max_sealed_lag_ns=" << data.maximumSealedLagNs;
    mediaGraphDiagnosticLog(true, MediaGraphDiagnosticPhase::RuntimeNode, out.str());
} catch (...) {
    // Diagnostic failures must not mask a platform failure or interrupt teardown.
}
} // namespace media::ffmpeg::graph
