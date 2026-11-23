#pragma once
#include "internal/graph/planner/realtime/MediaTsAcceptedWorkService.h"
#include "internal/graph/planner/realtime/MediaTsPrefixServicePlan.h"
#include "internal/graph/protocol/mpegts/MediaTsTransportPacketizer.h"
#include "internal/graph/runtime/buffer/MediaWireGlobalSequenceState.h"

namespace media::ffmpeg::graph {
class MediaTsAcceptedWorkPlanner final {
public:
    static ::media::Result<MediaTsPublishedWorkService> plan(
        std::span<MediaTsAcceptedReservationObservation> records,
        const MediaWireGlobalSequenceSnapshot& wire, std::uint64_t generation,
        MediaRunningTime observedNow, const MediaTsPrefixServicePlan& service);
    static ::media::Status validateTail(const MediaTsUnpublishedTail& tail,
        const MediaTsPublishedWorkService& accepted, const MediaTsPrefixServicePlan& service,
        std::optional<MediaRunningTime> maintenanceFinish = std::nullopt);
};
} // namespace media::ffmpeg::graph
