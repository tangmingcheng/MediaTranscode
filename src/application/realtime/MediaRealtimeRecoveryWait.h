#pragma once

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/diagnostics/MediaGraphRuntimeReport.h"
#include <chrono>

namespace media::ffmpeg::graph {
class MediaRealtimeRecoveryWait final {
public:
    using Clock = std::chrono::steady_clock;
    enum class Output { Encoded, Display, Inactive };

    void observe(const MediaGraphRuntimeReport& report, Clock::time_point now,
        Clock::time_point startedAt, Clock::time_point lastProgressAt,
        std::chrono::milliseconds timeout, Output output)
    {
        const bool consumingWithoutOutputs = output == Output::Inactive;
        const auto nowNanoseconds = std::chrono::duration_cast<
            std::chrono::nanoseconds>(now.time_since_epoch()).count();
        const auto inputWindowNanoseconds = std::chrono::duration_cast<
            std::chrono::nanoseconds>(timeout).count();
        const bool inputActive = report.lastInputReceivedAtNanoseconds &&
            nowNanoseconds >= *report.lastInputReceivedAtNanoseconds &&
            nowNanoseconds - *report.lastInputReceivedAtNanoseconds <
                inputWindowNanoseconds;
        // A live input can resume after silence or an RTCP departure. The
        // observation window changes diagnostics, never ownership of the graph.
        auto nextWait = RecoveryWait::None;
        if (!inputActive && now - startedAt >= timeout &&
            (consumingWithoutOutputs || now - lastProgressAt >= timeout)) {
            nextWait = RecoveryWait::Input;
        } else if (!consumingWithoutOutputs && now - lastProgressAt >= timeout) {
            nextWait = RecoveryWait::Output;
        }
        if (nextWait != m_wait) {
            const char* message = "realtime_recovery state=media_resumed";
            if (nextWait == RecoveryWait::Input)
                message = "realtime_recovery state=waiting_for_input";
            else if (nextWait == RecoveryWait::Output)
                message = output == Output::Display ? "realtime_recovery state=waiting_for_display_progress"
                    : "realtime_recovery state=waiting_for_encoded_progress";
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
                MediaGraphDiagnosticPhase::RuntimeNode, message);
            m_wait = nextWait;
        }
    }

private:
    enum class RecoveryWait { None, Input, Output };
    RecoveryWait m_wait = RecoveryWait::None;
};
} // namespace media::ffmpeg::graph
