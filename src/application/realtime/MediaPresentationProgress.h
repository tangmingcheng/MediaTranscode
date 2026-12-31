#pragma once

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/nodes/video/VideoPresentationNode.h"
#include "internal/graph/runtime/MediaGraphRuntime.h"

#include <chrono>
#include <span>
#include <string>
#include <vector>

namespace media::ffmpeg::graph {
class MediaPresentationProgress final {
public:
    struct Sample {
        std::uint64_t commits;
        bool waiting;
    };

    Status bind(MediaGraphRuntime& runtime, std::vector<std::unique_ptr<VideoPresentationNode>> sinks,
                std::span<const std::string> ports)
    {
        if (!m_outputs.empty() || sinks.empty() || sinks.size() != ports.size())
            return Status::failure(ErrorInfo::invalidArgument("presentation output binding mismatch"));
        m_outputs.reserve(sinks.size());
        for (std::size_t i = 0; i < sinks.size(); ++i) {
            auto* sink = sinks[i].get();
            if (!sink || sink->portId() != ports[i])
                return Status::failure(ErrorInfo::invalidArgument("presentation port differs from the planned sink"));
            if (auto status = runtime.registerRuntimeNode(std::move(sinks[i])); !status) return status;
            m_outputs.push_back({sink, 0, Clock::now()});
        }
        return Status::success();
    }

    Sample poll(bool diagnostics)
    {
        // Only an entirely disconnected group suspends the direct display watchdog.
        Sample total{0, true};
        const auto now = Clock::now();
        for (auto& [sink, previous, lastProgress] : m_outputs) {
            sink->requestRefresh();
            const auto count = sink->presented();
            const auto reason = sink->waitReason();
            const bool waiting = reason != MediaPresentationWait::None;
            if (count != previous || waiting) lastProgress = now;
            previous = count;
            total.commits += count;
            total.waiting &= waiting;
            if (diagnostics) {
                sink->reportLatency("progress");
                mediaGraphDiagnosticLog(diagnostics, MediaGraphDiagnosticPhase::RuntimeNode,
                    "presentation completed_commits=" + std::to_string(count) +
                        " waiting_device=" + std::to_string(waiting) +
                        " skipped_connected=" + std::to_string(sink->skipped()) +
                        " skipped_waiting=" + std::to_string(sink->skippedWaiting()) +
                        " generation_drops=" + std::to_string(sink->generationDrops()) +
                        " generation_purges=" + std::to_string(sink->generationPurges()) +
                        " port_id=" + sink->portId() +
                        " wait_reason=" + mediaPresentationWaitName(reason) +
                        " idle_ms=" + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                            now - lastProgress).count()));
            }
        }
        return total;
    }

private:
    using Clock = std::chrono::steady_clock;
    struct Output {
        VideoPresentationNode* sink; // Owned by the running graph.
        std::uint64_t previous;
        Clock::time_point lastProgress;
    };
    std::vector<Output> m_outputs;
};
} // namespace media::ffmpeg::graph
