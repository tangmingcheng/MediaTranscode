#pragma once

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/nodes/video/VideoPresentationNode.h"

namespace media::ffmpeg::graph {
struct MediaPresentationProgress {
    std::uint64_t commits;
    bool waiting;

    static MediaPresentationProgress poll(VideoPresentationNode& sink, bool diagnostics)
    {
        sink.requestRefresh();
        const MediaPresentationProgress sample{sink.presented(), sink.waiting()};
        if (diagnostics)
            mediaGraphDiagnosticLog(diagnostics, MediaGraphDiagnosticPhase::RuntimeNode,
                "presentation completed_commits=" + std::to_string(sample.commits) +
                    " waiting_device=" + std::to_string(sample.waiting) +
                    " skipped_connected=" + std::to_string(sink.skipped()) +
                    " skipped_waiting=" + std::to_string(sink.skippedWaiting()));
        return sample;
    }
};
} // namespace media::ffmpeg::graph
