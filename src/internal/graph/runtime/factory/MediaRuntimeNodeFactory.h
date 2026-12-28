#pragma once

#include "internal/graph/core/MediaNode.h"
#include "internal/graph/runtime/MediaRuntimeNode.h"
#include "internal/graph/runtime/factory/MediaRuntimeNodeBinding.h"
#include "internal/graph/runtime/factory/MediaAvAggregateRuntimeDependencies.h"
#include "internal/graph/runtime/compilation/MediaAvGenerationParticipantAssembler.h"
#include "internal/graph/sync/MediaPlaybackEpochActivationCapability.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"
#include "internal/graph/sync/startup/MediaAvStartupVideoPreparationCapability.h"
#include "internal/graph/protocol/MediaProtocolOutputRuntimeAuthority.h"
#include "internal/graph/runtime/storage/MediaLineageAllocationScope.h"
#include "internal/graph/runtime/resource/MediaPreparationMemoryResource.h"
#include "media_transcode/Result.h"

#include <memory>
#include <optional>

namespace media::ffmpeg::graph {

class VideoDecodeNode;
class MediaDemuxTimestampClockMapper;
class MediaDatagramServiceScopeArbiter;

struct MediaDecodedDemuxPacketClockBinderNodePlan;
struct MediaNetworkStorageWakeupPlan;
struct MediaProtocolGenerationStorageInstance;

struct MediaRuntimeGenerationPurgeRegistration final {
    MediaAvGenerationParticipant participant;
    MediaAvGenerationPurgeRegistration registration;
};

class MediaRuntimeNodeFactory final {
public:
    static ::media::Result<std::unique_ptr<VideoDecodeNode>> createVideoDecoder(
        const MediaNode& node, MediaLineageAllocationScope allocation);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>> create(const MediaNode& node);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>> create(
        const MediaNode& node,
        MediaPreparedRealtimeInputBinding* binding);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>> create(
        const MediaNode& node,
        MediaPreparedRealtimeInputBinding* binding,
        const std::shared_ptr<MediaAvStartupVideoPreparationState>&
            videoPreparationState);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>> create(
        const MediaNode& node,
        MediaPreparedRealtimeInputBinding* binding,
        const std::shared_ptr<MediaAvStartupVideoPreparationState>&
            videoPreparationState,
        const std::shared_ptr<MediaProtocolOutputRuntimeAuthority>&
            protocolOutputAuthority,
        const std::shared_ptr<MediaDatagramServiceScopeArbiter>& serviceScopeArbiter,
        const MediaNetworkStorageWakeupPlan* storageWakeups,
        const MediaProtocolGenerationStorageInstance* generationStorage);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>>
    createDecodedVideoStartup(
        const MediaNode& node, std::shared_ptr<MediaAvSyncGroupRuntime> group,
        std::shared_ptr<MediaPreparationMemoryResource> allocation);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>> createCanonicalInput(
        const MediaNode& node, MediaLineageAllocationScope allocation);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>> createStartupBinder(
        const MediaNode& node, MediaLineageAllocationScope allocation);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>> createStartupCoordinator(
        const MediaNode& node, MediaLineageAllocationScope allocation);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>>
    createVideoPreparation(
        const MediaNode& node,
        std::shared_ptr<MediaAvSyncGroupRuntime> group,
        const std::shared_ptr<MediaAvStartupVideoPreparationState>& preparation,
        MediaLineageAllocationScope allocation);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>>
    createContinuousAggregateNode(
        const MediaNode& node,
        MediaAvAggregateRuntimeDependencies dependencies);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>>
    createActivatedStartupReleaseSequencer(
        const MediaNode& node,
        MediaPlaybackEpochActivationCapability capability,
        const std::shared_ptr<MediaAvStartupVideoPreparationState>&
            videoPreparationState);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>>
    createVideoOutputScheduler(
        const MediaNode& node,
        std::shared_ptr<MediaProtocolOutputRuntimeAuthority> authority);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>>
    createMpegTsRtpSdpPublisher(
        const MediaNode& node,
        std::shared_ptr<MediaProtocolOutputRuntimeAuthority> authority);
    static ::media::Result<std::unique_ptr<MediaRuntimeNode>>
    createDemuxPacketClockBinder(
        const MediaNode& node,
        const MediaDecodedDemuxPacketClockBinderNodePlan& decoded,
        std::shared_ptr<MediaDemuxTimestampClockMapper> mapper,
        std::shared_ptr<MediaAvSyncGroupRuntime> syncGroup);
    static std::optional<MediaRuntimeGenerationPurgeRegistration>
    generationPurgeRegistration(MediaRuntimeNode& node);
    static ::media::Result<MediaRuntimeGenerationPurgeRegistration>
    generationPurgeRegistrationForSource(
        MediaRuntimeNode& node, const MediaAvSyncGroupKey& groupKey);
    static bool supported(MediaNodeKind kind) noexcept;
};

} // namespace media::ffmpeg::graph
