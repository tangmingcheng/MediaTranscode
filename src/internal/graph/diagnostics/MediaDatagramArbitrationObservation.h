#pragma once
#include "internal/graph/diagnostics/MediaDiagnosticMasterClock.h"
#include <cstdint>
#include <limits>
#include <ostream>

namespace media::ffmpeg::graph {
// Fixed owner-thread record for one physical datagram. Samples are supplied by
// existing master-clock reads; elapsed retry time includes scheduling and work.
struct MediaDatagramArbitrationObservation final {
    std::uint64_t generation = 0, sequence = 0;
    std::uint64_t trySubmits = 0, scopeAttempts = 0, scopeGranted = 0;
    std::uint64_t activeDenied = 0, nonHeadDenied = 0, tatDenied = 0;
    std::uint64_t reservationPermits = 0, reservationPermitRetries = 0;
    std::uint64_t submitPermits = 0, submitPermitRetries = 0;
    std::uint64_t scopeReentries = 0, permitReentries = 0;
    std::uint64_t scopeInlineRetries = 0;
    bool incomplete = false;
    enum class Retry { None, Scope, Permit };
    Retry awaiting = Retry::None;
    std::optional<MediaRunningTime> firstTryAt, lastTryAt;
    std::optional<MediaRunningTime> lastScopeDeniedAt, lastScopeNotBefore;
    std::optional<MediaRunningTime> scopeReenteredAt, permitReenteredAt;
    std::optional<MediaRunningTime> scopeInlineRetriedAt;

    void increment(std::uint64_t& count) noexcept {
        if (count == (std::numeric_limits<std::uint64_t>::max)()) incomplete = true;
        else ++count;
    }
    void enter(MediaRunningTime now, bool sameInvocationRetry) noexcept {
        increment(trySubmits);
        if (!firstTryAt) firstTryAt = now;
        if (lastTryAt && now < *lastTryAt) incomplete = true;
        lastTryAt = now;
        if (awaiting == Retry::Scope) {
            if (sameInvocationRetry) { increment(scopeInlineRetries); scopeInlineRetriedAt = now; }
            else { increment(scopeReentries); scopeReenteredAt = now; }
        }
        if (awaiting == Retry::Permit) { increment(permitReentries); permitReenteredAt = now; }
        awaiting = Retry::None;
    }
    void append(std::ostream& out) const {
        out << " arbitration_generation=" << generation << " arbitration_sequence=" << sequence
            << " try_submit_count=" << trySubmits << " scope_attempt_count=" << scopeAttempts
            << " scope_granted_count=" << scopeGranted << " scope_active_denied=" << activeDenied
            << " scope_non_head_denied=" << nonHeadDenied << " scope_tat_denied=" << tatDenied
            << " reservation_permit_attempts=" << reservationPermits
            << " reservation_permit_retries=" << reservationPermitRetries
            << " submit_permit_attempts=" << submitPermits << " submit_permit_retries=" << submitPermitRetries
            << " scope_worker_reentries=" << scopeReentries << " permit_worker_reentries=" << permitReentries
            << " scope_same_invocation_retries=" << scopeInlineRetries
            << " arbitration_incomplete=" << incomplete;
        appendMediaDiagnosticMasterTime(out, "first_try_submit", firstTryAt);
        appendMediaDiagnosticMasterTime(out, "last_try_submit", lastTryAt);
        appendMediaDiagnosticMasterTime(out, "last_scope_denied", lastScopeDeniedAt);
        appendMediaDiagnosticMasterTime(out, "last_scope_not_before", lastScopeNotBefore);
        appendMediaDiagnosticMasterTime(out, "scope_reentered", scopeReenteredAt);
        appendMediaDiagnosticMasterTime(out, "scope_same_invocation_retried", scopeInlineRetriedAt);
        appendMediaDiagnosticMasterTime(out, "permit_reentered", permitReenteredAt);
    }
};
} // namespace media::ffmpeg::graph
