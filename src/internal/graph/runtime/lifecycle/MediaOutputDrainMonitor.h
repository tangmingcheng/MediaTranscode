#pragma once

#include "internal/graph/core/MediaNodeId.h"
#include "internal/graph/model/MediaRuntimeBranchDrainPlan.h"
#include "media_transcode/Result.h"

#include <chrono>
#include <functional>
#include <span>
#include <variant>

namespace media::ffmpeg::graph {
class MediaGraphRuntime;
class MediaAvOutputSchedulerNode;
struct MediaAvOutputDomainRuntimeState;
struct MediaScheduledOutputDrainPlan;

::media::Status drainScheduledOutput(MediaGraphRuntime& runtime,
    const MediaScheduledOutputDrainPlan& plan, std::chrono::milliseconds pollInterval);

using MediaOutputDrainOwner = std::variant<
    std::reference_wrapper<const MediaAvOutputDomainRuntimeState>,
    std::reference_wrapper<const MediaAvOutputSchedulerNode>>;

// The runtime owns the workers and their registration for the entire wait.
::media::Status waitForOutputDrain(MediaGraphRuntime& runtime,
    const MediaRuntimeBranchDrainPlan& plan, std::chrono::milliseconds pollInterval,
    std::span<const MediaNodeId> members, MediaOutputDrainOwner owner);
} // namespace media::ffmpeg::graph
