#pragma once

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"

#include <cstdint>
#include <string>

namespace media::ffmpeg::graph {

// Owned by the demux node. Never retain packet data or format text on ingestion.
struct MediaTsDemuxDiscards {
    struct Counter {
        std::uint64_t count{};
        int stream{};
        std::int64_t pts{};
        std::int64_t dts{};
        std::uint64_t offset{};
        std::uint64_t generation{};

        void record(int index, std::int64_t presentation, std::int64_t decode,
            std::uint64_t evidence, std::uint64_t projection) noexcept
        {
            if (++count != 1) return;
            stream = index;
            pts = presentation;
            dts = decode;
            offset = evidence;
            generation = projection;
        }

        void report(const char* reason) const
        {
            if (!count) return;
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
                MediaGraphDiagnosticPhase::RuntimeNode,
                std::string("ts_demux_discard reason=") + reason +
                " count=" + std::to_string(count) +
                " first_stream=" + std::to_string(stream) +
                " first_pts=" + std::to_string(pts) +
                " first_dts=" + std::to_string(dts) +
                " first_evidence=" + std::to_string(offset) +
                " first_generation=" + std::to_string(generation));
        }
    };

    Counter supersededReset;
    Counter retiredCheckpoint;
    Counter invalidAcquiringPes;
    Counter invalidLockedPes;
    Counter invalidBoundaryPes;
    Counter retiredProjection;

    void reportAndReset() noexcept
    {
        if (mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) {
            try {
                supersededReset.report("superseded_reset");
                retiredCheckpoint.report("retired_checkpoint");
                invalidAcquiringPes.report("invalid_acquiring_pes");
                invalidLockedPes.report("invalid_locked_pes");
                invalidBoundaryPes.report("invalid_boundary_pes");
                retiredProjection.report("retired_projection");
            } catch (...) {
                // Diagnostic formatting must not prevent session teardown.
            }
        }
        *this = {};
    }
};

} // namespace media::ffmpeg::graph
