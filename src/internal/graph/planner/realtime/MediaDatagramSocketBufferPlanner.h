#pragma once

#include "internal/graph/planner/realtime/MediaDatagramShapingPlan.h"
#include "media_transcode/Result.h"

#include <cstdint>
#include <string>

namespace media::ffmpeg::graph {

struct MediaRealtimeDeploymentMtuFact;

struct MediaDatagramSocketBufferPlatformCapability final {
    MediaDatagramSocketBufferAccounting accounting;
    std::uint64_t minimumEffectiveBytes;
    std::uint64_t maximumEffectiveBytes;
    std::uint64_t maximumApiRequestedBytes;
    std::string authority;
    std::uint64_t requiredEffectiveBytes;
    std::uint64_t linuxDatagramChargeBytes = 0;
};

class MediaDatagramSocketBufferPlatformCapabilityProbe final {
public:
    static ::media::Result<MediaDatagramSocketBufferPlatformCapability>
    scan(
        std::uint64_t minimumRequiredEffectiveBytes,
        const MediaRealtimeDeploymentMtuFact& route,
        std::uint64_t maximumPayloadBytes,
        std::uint64_t socketDatagrams) noexcept;

private:
    MediaDatagramSocketBufferPlatformCapabilityProbe() = delete;
};

class MediaDatagramSocketBufferPlanner final {
public:
    static ::media::Result<MediaDatagramSocketBufferPlan> plan(
        const MediaDatagramSocketBufferPlatformCapability& capability,
        std::uint64_t maximumAtomicDatagrams) noexcept;

private:
    MediaDatagramSocketBufferPlanner() = delete;
};

} // namespace media::ffmpeg::graph
