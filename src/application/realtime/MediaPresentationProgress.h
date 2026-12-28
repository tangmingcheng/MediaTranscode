#pragma once

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/nodes/video/VideoPresentationNode.h"
#include "internal/graph/runtime/MediaGraphRuntime.h"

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
            if (!sink) return Status::failure(ErrorInfo::notInitialized("missing presentation node"));
            if (auto status = runtime.registerRuntimeNode(std::move(sinks[i])); !status) return status;
            m_outputs.push_back({sink, ports[i]});
        }
        return Status::success();
    }

    Sample poll(bool diagnostics) const
    {
        // Only an entirely disconnected group suspends the direct display watchdog.
        Sample total{0, true};
        for (const auto& [sink, port] : m_outputs) {
            sink->requestRefresh();
            const auto count = sink->presented();
            const auto waiting = sink->waiting();
            total.commits += count;
            total.waiting &= waiting;
            if (diagnostics)
                mediaGraphDiagnosticLog(diagnostics, MediaGraphDiagnosticPhase::RuntimeNode,
                    "presentation completed_commits=" + std::to_string(count) +
                        " waiting_device=" + std::to_string(waiting) +
                        " skipped_connected=" + std::to_string(sink->skipped()) +
                        " skipped_waiting=" + std::to_string(sink->skippedWaiting()) +
                        " port_id=" + port);
        }
        return total;
    }

private:
    struct Output {
        VideoPresentationNode* sink; // Owned by the running graph.
        std::string port;
    };
    std::vector<Output> m_outputs;
};
} // namespace media::ffmpeg::graph
