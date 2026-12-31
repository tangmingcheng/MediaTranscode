#pragma once

#include "internal/graph/diagnostics/MediaDatagramBatchObservation.h"
#include <type_traits>

namespace media::ffmpeg::graph {

// Owner-thread values only. Formatting during expiry can delay the next reservation.
struct MediaDatagramExpiryObservation final {
    std::uint64_t generation;
    std::uint64_t endpoint;
    std::uint64_t sequence;
    MediaRunningTime release;
    MediaRunningTime deadline;
    MediaRunningTime latestStart;
    std::optional<MediaWireProtocolDeadlineObservation> protocolDeadline;
    std::size_t batchIndex;
    std::size_t batchSize;
    bool observedWouldBlock;
    MediaDatagramReservationObservation reservation;
    MediaDatagramBatchObservation preceding;
    MediaDatagramBatchObservation prefix;

    void log() const noexcept
    {
        if (!mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) return;
        preceding.log("preceding_expiry");
        prefix.log("expiry_prefix");
        try {
            std::ostringstream out;
            out << "datagram_expiry_trace generation=" << generation
                << " endpoint=" << endpoint << " sequence=" << sequence
                << " batch_index=" << batchIndex << " batch_size=" << batchSize
                << " batch_observed_would_block=" << observedWouldBlock;
            appendMediaDiagnosticMasterTime(out, "release", release);
            appendMediaDiagnosticMasterTime(out, "deadline", deadline);
            appendMediaDiagnosticMasterTime(out, "latest_start", latestStart);
            appendMediaDiagnosticMasterTime(out, "reservation_sampled", reservation.snapshotSampledAt);
            reservation.append(out);
            appendMediaWireProtocolDeadlineDiagnostic(out, protocolDeadline);
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
                MediaGraphDiagnosticPhase::RuntimeNode, out.str());
        } catch (...) {
            // Diagnostics cannot affect sender teardown.
        }
    }
};

static_assert(std::is_trivially_copyable_v<MediaDatagramExpiryObservation>);

struct MediaDatagramExpiryCategory final {
    std::uint64_t count = 0;
    std::optional<MediaDatagramExpiryObservation> first;

    void emitPending() noexcept
    {
        if (first) first->log();
        first.reset();
    }
};

} // namespace media::ffmpeg::graph
