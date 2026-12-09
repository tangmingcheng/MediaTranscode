#include "internal/graph/planner/realtime/MediaRealtimeTransportTimingPlanner.h"

#include <sstream>

namespace media::ffmpeg::graph {

::media::Result<MediaRealtimeTransportTimingPlan>
MediaRealtimeTransportTimingPlanner::plan(
    const MediaRealtimeDeploymentLatencyBudget& latency)
{
    if (latency.maximumResidence <= MediaRunningTime::fromNanoseconds(0) ||
        latency.targetResidence <= MediaRunningTime::fromNanoseconds(0) ||
        latency.targetResidence > latency.maximumResidence ||
        latency.maximumReleaseJitter <= MediaRunningTime::fromNanoseconds(0) ||
        latency.maximumReleaseJitter >= latency.maximumResidence ||
        latency.authority.empty() || latency.releaseJitterAuthority.empty()) {
        std::ostringstream detail;
        detail << "realtime transport timing requires an authoritative wire latency budget"
               << " target_residence_ns=" << latency.targetResidence.nanoseconds()
               << " maximum_residence_ns=" << latency.maximumResidence.nanoseconds()
               << " maximum_release_jitter_ns=" << latency.maximumReleaseJitter.nanoseconds()
               << " residence_authority=" << latency.authority
               << " jitter_authority=" << latency.releaseJitterAuthority;
        return ::media::Result<MediaRealtimeTransportTimingPlan>::failure(
            ::media::ErrorInfo::invalidArgument(detail.str()));
    }
    return ::media::Result<MediaRealtimeTransportTimingPlan>::success({
        latency.maximumResidence,
        latency.authority +
            "+sender-transport-lead-covers-immutable-wire-residence", latency.maximumResidence});
}

} // namespace media::ffmpeg::graph
