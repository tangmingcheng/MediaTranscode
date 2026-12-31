#include "internal/graph/planner/realtime/MediaOutputReservationStoragePlanner.h"
#include "internal/graph/runtime/factory/MediaRuntimeNodeFactory.h"
#include <type_traits>

#include "internal/graph/nodes/audio/AudioCodecResolverNode.h"
#include "internal/graph/nodes/audio/AudioDecodeNode.h"
#include "internal/graph/nodes/audio/AudioEncodeNode.h"
#include "internal/graph/nodes/audio/AudioResampleNode.h"
#include "internal/graph/nodes/audio/MediaAudioStartupTrimNode.h"
#include "internal/graph/sync/lineage/MediaAudioLineageExecutionMode.h"
#include "internal/graph/sync/lineage/MediaAudioLineageStagePreparation.h"
#include "internal/graph/nodes/control/ControlSignalNode.h"
#include "internal/graph/nodes/debug/DebugDumpNode.h"
#include "internal/graph/nodes/debug/TraceProbeNode.h"
#include "internal/graph/nodes/demux/DemuxNode.h"
#include "internal/graph/nodes/demux/MpegTsDemuxNode.h"
#include "internal/graph/nodes/demux/StreamSplitNode.h"
#include "internal/graph/nodes/input/FileInputNode.h"
#include "internal/graph/nodes/input/CaptureInputNode.h"
#include "internal/graph/nodes/input/RawRtpInputNode.h"
#include "internal/graph/nodes/input/MediaRtpControlOutputNode.h"
#include "internal/graph/nodes/input/RealtimeInputNode.h"
#include "internal/graph/nodes/lifecycle/EofBarrierNode.h"
#include "internal/graph/nodes/lifecycle/FinalizeNode.h"
#include "internal/graph/nodes/lifecycle/FlushNode.h"
#include "internal/graph/nodes/merge/PacketMergeNode.h"
#include "internal/graph/nodes/metadata/CodecResolverNode.h"
#include "internal/graph/nodes/metadata/MetadataProbeNode.h"
#include "internal/graph/model/MediaTranscodeStreamSetCodec.h"
#include "internal/graph/nodes/mux/FileMuxNode.h"
#include "internal/graph/nodes/mux/ProjectMpegTsMuxSessionAdapter.h"
#include "internal/graph/nodes/mux/ScheduledRtpPacketizerSessionFactory.h"
#include "internal/graph/nodes/output/FileOutputNode.h"
#include "internal/graph/nodes/output/SdpWriterNode.h"
#include "internal/graph/nodes/output/MediaRtpSdpPublisherNode.h"
#include "internal/graph/nodes/output/MediaMpegTsRtpSdpPublisherNode.h"
#include "internal/graph/nodes/output/MediaScheduledDatagramSenderNode.h"
#include "internal/graph/nodes/output/MediaDatagramTransportPlanSourceNode.h"
#include "internal/graph/nodes/output/MediaDatagramTransportPlanSourceNodePlanCodec.h"
#include "internal/graph/nodes/output/MediaRtpDatagramMaterializerNode.h"
#include "internal/graph/nodes/output/MediaMpegTsDatagramMaterializerNode.h"
#include "internal/graph/nodes/output/MediaRtpDatagramMaterializerNodePlanCodec.h"
#include "internal/graph/nodes/output/MediaProjectMpegTsPlanSourceNode.h"
#include "internal/graph/nodes/output/MediaProjectMpegTsPlanSourceNodePlanCodec.h"
#include "internal/graph/nodes/output/MediaScheduledTsAccessUnitAdapterNode.h"
#include "internal/graph/nodes/packet/PacketNormalizeNode.h"
#include "internal/graph/nodes/packet/PacketSourceConfigNode.h"
#include "internal/graph/nodes/packet/PacketStartGateNode.h"
#include "internal/graph/nodes/route/FrameRouteNode.h"
#include "internal/graph/nodes/split/PacketFanoutNode.h"
#include "internal/graph/nodes/sync/MediaRtpClockGroupNode.h"
#include "internal/graph/nodes/sync/MediaRtpPacketClockBinderNode.h"
#include "internal/graph/nodes/sync/MediaDemuxPacketClockBinderNode.h"
#include "internal/graph/nodes/sync/MediaDemuxPacketClockBinderNodePlanCodec.h"
#include "internal/graph/nodes/sync/MediaRtpClockSnapshotFanoutNode.h"
#include "internal/graph/nodes/sync/MediaAvStartupCoordinatorNode.h"
#include "internal/graph/nodes/sync/MediaAvStartupCoordinatorNodePreparation.h"
#include "internal/graph/nodes/sync/MediaAvOutputSchedulerNode.h"
#include "internal/graph/nodes/sync/MediaAvContinuousAggregateNode.h"
#include "internal/graph/nodes/sync/MediaVideoOutputSchedulerNode.h"
#include "internal/graph/nodes/sync/MediaPlaybackEpochBinderNode.h"
#include "internal/graph/planner/realtime/MediaStartupSharedObjectPlanner.h"
#include "internal/graph/nodes/sync/MediaCanonicalInputNode.h"
#include "internal/graph/nodes/sync/MediaLockedPacketGateNode.h"
#include "internal/graph/sync/MediaProtocolOutputGenerationState.h"
#include "internal/graph/nodes/sync/MediaAvBoundReleaseExtractorNode.h"
#include "internal/graph/nodes/sync/MediaAvStartupClockNode.h"
#include "internal/graph/nodes/sync/MediaActivatedStartupReleaseSequencerNode.h"
#include "internal/graph/nodes/sync/MediaRtpSourceClockStateAdapterNode.h"
#include "internal/graph/nodes/sync/MediaSourceClockStateFanoutNode.h"
#include "internal/graph/nodes/sync/MediaAudioDriftControllerNode.h"
#include "internal/graph/nodes/sync/MediaEncodedAudioCanonicalizerNode.h"
#include "internal/graph/nodes/sync/MediaScheduledOutputRouterNode.h"
#include "internal/graph/nodes/MediaRequiredNodeOptions.h"
#include "internal/graph/nodes/video/HardwareTransferNode.h"
#include "internal/graph/nodes/video/VideoDecodeNode.h"
#include "internal/graph/nodes/video/VideoOutputFanoutNode.h"
#include "internal/graph/nodes/video/EncodedVideoOutputFanoutNode.h"
#include "internal/graph/nodes/video/VideoEncodeNode.h"
#include "internal/graph/nodes/video/VideoFilterNode.h"
#include "internal/graph/nodes/video/MediaVideoFilterExecutionPlanCodec.h"
#include "internal/graph/nodes/video/VideoPreparationNode.h"
#include "internal/graph/nodes/sync/MediaDecodedVideoStartupNode.h"
#include "internal/graph/nodes/video/VideoFrameRateNode.h"
#include "internal/graph/nodes/video/VideoTimestampNode.h"
#include "internal/graph/sync/lineage/MediaVideoLineageStagePreparation.h"
#include "internal/graph/sync/lineage/MediaVideoLineageCopyOpaqueOption.h"
#include "internal/graph/sync/lineage/MediaVideoDecodeLineageOption.h"
#include "internal/graph/sync/lineage/MediaVideoFrameRateState.h"
#include "internal/graph/nodes/mux/ScheduledRtpPacketizerSessionFactory.h"
#include "internal/graph/runtime/filesystem/MediaPlatformAtomicFileReplacePort.h"
#include "internal/graph/runtime/network/MediaSocketRuntime.h"
#ifdef _WIN32
#include "internal/graph/runtime/network/windows/MediaWindowsDatagramTransmitPort.h"
#else
#include "internal/graph/runtime/network/linux/MediaLinuxDatagramTransmitPort.h"
#endif

#include <new>

namespace media::ffmpeg::graph {
namespace {

template<class Session>
::media::Result<std::shared_ptr<Session>> createGenerationSession(
    const MediaNode& node, const MediaProtocolGenerationStorageInstance* planned)
{
    using Result = ::media::Result<std::shared_ptr<Session>>;
    if (!planned || planned->owner != node.id || planned->kind != node.kind)
        return Result::failure(::media::ErrorInfo::notInitialized(
            "Materializer requires its sealed generation storage instance"));
    auto budget = MediaNetworkStorageBudget::create(planned->geometry.totalBytes,
        MediaStandaloneStorage<MediaNetworkStorageDomain>{}, MediaStorageReleaseUnobserved{});
    if (!budget) return Result::failure(budget.error());
    auto resource = MediaNetworkMemoryResource::create(budget.value());
    if (!resource) return Result::failure(resource.error());
    auto session = Session::create(planned->geometry, resource.value());
    if (!session) return Result::failure(session.error());
    // Every byte in this fixed pool belongs to the one shared session and two
    // slots. No activation/purge can allocate a fourth block from this pool.
    if (budget.value()->snapshot().actualRetainedBytes != planned->geometry.totalBytes)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Generation storage allocation differs from admitted pool bytes"));
    return session;
}

template <typename Node>
std::optional<MediaRuntimeGenerationPurgeRegistration>
fixedGenerationPurgeRegistration(
    MediaRuntimeNode& runtime,
    MediaAvGenerationParticipant participant)
{
    auto* node = dynamic_cast<Node*>(&runtime);
    if (!node) return std::nullopt;
    return MediaRuntimeGenerationPurgeRegistration{
        participant,
        {std::string(node->generationPurgeIdentity()),
         node->generationPurgeTarget()}};
}

::media::Result<MediaAvSyncGroupKey> requiredSyncGroup(
    const MediaNode& node,
    const char* nodeName,
    const char* optionName)
{
    auto group = requiredNodeOption(&node.options, nodeName, optionName);
    if (!group) {
        return ::media::Result<MediaAvSyncGroupKey>::failure(group.error());
    }
    MediaAvSyncGroupKey groupKey(std::move(group).value());
    if (!groupKey.valid()) {
        return ::media::Result<MediaAvSyncGroupKey>::failure(
            ::media::ErrorInfo::invalidArgument(
                std::string(nodeName) + " requires a valid planned sync group"));
    }
    return ::media::Result<MediaAvSyncGroupKey>::success(std::move(groupKey));
}

template <typename Node, typename... Role>
::media::Result<std::unique_ptr<MediaRuntimeNode>> createVideoLineageStage(
    const MediaNode& node, std::string_view identity, Role... role)
{
    auto prepared = prepareMediaVideoLineageStage(node, identity, MediaRuntimeLineageAllocation{});
    if (!prepared) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            prepared.error());
    }
    if (prepared.value()) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<Node>(node.id, std::move(prepared).value(), role...));
    }
    return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
        std::make_unique<Node>(node.id));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> createVideoFrameRateStage(
    const MediaNode& node)
{
    auto capacity = prepareMediaVideoLineageStageCapacity(
        node, VideoFrameRateNode::generationPurgeIdentity());
    if (!capacity) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            capacity.error());
    }
    auto grid = prepareMediaVideoDisplayGrid(node);
    if (!grid) return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(grid.error());
    if (capacity.value()) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<VideoFrameRateNode>(
                node.id, std::make_shared<MediaVideoFrameRateState>(true, std::move(grid).value())));
    }
    return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
        std::make_unique<VideoFrameRateNode>(node.id));
}

::media::Result<MediaAudioLineageExecutionMode> requireAudioLineageMode(
    const MediaNode& node)
{
    if (!node.options.has(std::string(MediaAudioLineageModeOptionKey))) {
        return ::media::Result<MediaAudioLineageExecutionMode>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Audio runtime stage requires explicit audio lineage mode"));
    }
    const std::string mode = node.options.value(
        std::string(MediaAudioLineageModeOptionKey));
    if (mode == mediaAudioLineageExecutionModeName(
                    MediaAudioLineageExecutionMode::LegacyPlainPacket)) {
        return ::media::Result<MediaAudioLineageExecutionMode>::success(
            MediaAudioLineageExecutionMode::LegacyPlainPacket);
    }
    if (mode == mediaAudioLineageExecutionModeName(
                    MediaAudioLineageExecutionMode::SynchronizedReleasedAudio)) {
        return ::media::Result<MediaAudioLineageExecutionMode>::success(
            MediaAudioLineageExecutionMode::SynchronizedReleasedAudio);
    }
    return ::media::Result<MediaAudioLineageExecutionMode>::failure(
        ::media::ErrorInfo::invalidArgument(
            "Audio runtime stage rejects unknown audio lineage mode"));
}

template <typename Node>
::media::Result<std::unique_ptr<MediaRuntimeNode>> createAudioLineageStage(
    const MediaNode& node)
{
    auto mode = requireAudioLineageMode(node);
    if (!mode) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(mode.error());
    }
    auto prepared = prepareMediaAudioLineageStage(
        node, Node::generationPurgeIdentity());
    if (!prepared) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            prepared.error());
    }
    if constexpr (std::is_same_v<Node, AudioEncodeNode>) {
        std::optional<MediaAudioEncoderFifoRetentionPlan> retention;
        if (mode.value() == MediaAudioLineageExecutionMode::SynchronizedReleasedAudio) {
            auto input = requiredPositiveIntNodeOption(&node.options, "AudioEncodeNode", "audio.fifo.input_samples");
            auto samples = requiredPositiveIntNodeOption(&node.options, "AudioEncodeNode", "audio.fifo.samples");
            auto bytes = requiredPositiveIntNodeOption(&node.options, "AudioEncodeNode", "audio.fifo.bytes");
            auto fragments = requiredPositiveIntNodeOption(&node.options, "AudioEncodeNode", "audio.fifo.fragments");
            auto frame = requiredPositiveIntNodeOption(&node.options, "AudioEncodeNode", "audio.fifo.frame_samples");
            if (!input || !samples || !bytes || !fragments || !frame) {
                return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                    !input ? input.error() : !samples ? samples.error() :
                    !bytes ? bytes.error() : !fragments ? fragments.error() :
                    frame.error());
            }
            retention = MediaAudioEncoderFifoRetentionPlan{input.value(), samples.value(),
                bytes.value(), static_cast<std::size_t>(fragments.value()), frame.value()};
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<Node>(node.id, mode.value(),
                std::make_shared<typename Node::LineageState>(mode.value(),
                    prepared.value().capacity, std::move(retention))));
    } else {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<Node>(node.id, mode.value(),
                std::make_shared<typename Node::LineageState>(
                    mode.value(), prepared.value().capacity)));
    }
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> createAudioStartupTrimStage(
    const MediaNode& node)
{
    auto mode = requireAudioLineageMode(node);
    if (!mode || mode.value() !=
            MediaAudioLineageExecutionMode::SynchronizedReleasedAudio) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            mode ? ::media::ErrorInfo::invalidArgument(
                       "Audio startup trim requires synchronized audio lineage mode")
                 : mode.error());
    }
    auto prepared = prepareMediaAudioLineageStage(
        node, MediaAudioStartupTrimNode::generationPurgeIdentity());
    if (!prepared) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            prepared.error());
    }
    return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
        std::make_unique<MediaAudioStartupTrimNode>(
            node.id,
            std::make_shared<MediaAudioStartupTrimNode::LineageState>(
                mode.value(), prepared.value().capacity)));
}

} // namespace

::media::Result<std::unique_ptr<VideoDecodeNode>> MediaRuntimeNodeFactory::createVideoDecoder(
    const MediaNode& node, MediaLineageAllocationScope allocation)
{
    using Created = ::media::Result<std::unique_ptr<VideoDecodeNode>>;
    if (node.kind != MediaNodeKind::VideoDecode)
        return Created::failure(ErrorInfo::invalidArgument("Expected a video decoder declaration"));
    auto copy = parseMediaVideoLineageCopyOpaqueOption(&node.options, "video.lineage.decoder_copy_opaque");
    if (!copy) return Created::failure(copy.error());
    auto product = parseMediaVideoDecodeLineageOption(&node.options, copy.value());
    if (!product) return Created::failure(product.error());
    auto registry = prepareMediaVideoLineageStage(
        node, VideoDecodeNode::generationPurgeIdentity(), std::move(allocation));
    if (!registry) return Created::failure(registry.error());
    if (product.value().has_value() != static_cast<bool>(registry.value()))
        return Created::failure(ErrorInfo::invalidArgument("Decoder lineage product requires its planned registry"));
    return Created::success(std::make_unique<VideoDecodeNode>(
        node.id, std::move(registry).value(), product.value(), copy.value()));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::create(const MediaNode& node)
{
    return create(node, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::create(
    const MediaNode& node,
    MediaPreparedRealtimeInputBinding* binding)
{
    return create(node, binding, nullptr, nullptr, nullptr, nullptr, nullptr);
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::create(
    const MediaNode& node,
    MediaPreparedRealtimeInputBinding* binding,
    const std::shared_ptr<MediaAvStartupVideoPreparationState>&
        videoPreparationState)
{
    return create(node, binding, videoPreparationState, nullptr, nullptr, nullptr, nullptr);
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::create(
    const MediaNode& node,
    MediaPreparedRealtimeInputBinding* binding,
    const std::shared_ptr<MediaAvStartupVideoPreparationState>&
        videoPreparationState,
    const std::shared_ptr<MediaProtocolOutputRuntimeAuthority>&
        protocolOutputAuthority,
    const std::shared_ptr<MediaDatagramServiceScopeArbiter>& serviceScopeArbiter,
    const MediaNetworkStorageWakeupPlan* storageWakeups,
    const MediaProtocolGenerationStorageInstance* generationStorage)
{
    switch (node.kind) {
    case MediaNodeKind::FileInput:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<FileInputNode>(node.id));
    case MediaNodeKind::CaptureInput: {
        using Created = ::media::Result<std::unique_ptr<MediaRuntimeNode>>;
        if (!binding || binding->nodeId != node.id || binding->expectedKind != MediaPreparedRealtimeInputKind::Capture ||
            binding->prepared.kind() != MediaPreparedRealtimeInputKind::Capture)
            return Created::failure(ErrorInfo::notInitialized("capture input requires a matching prepared device"));
        auto count = requiredPositiveIntNodeOption(&node.options, "CaptureInputNode", "capture.buffer_count");
        if (!count) return Created::failure(count.error());
        auto buffer = binding->prepared.releaseBuffer();
        if (!buffer) return Created::failure(buffer.error());
        auto* capture = dynamic_cast<MediaPreparedCaptureBuffer*>(buffer.value().get());
        if (!capture) return Created::failure(ErrorInfo::internalError("invalid prepared capture buffer"));
        auto session = capture->takeSession();
        if (!session) return Created::failure(session.error());
        std::optional<int> audioBlock;
        if (node.options.has("capture.audio_block_samples")) {
            auto limit = requiredPositiveIntNodeOption(&node.options, "CaptureInputNode", "capture.audio_block_samples");
            if (!limit) return Created::failure(limit.error());
            audioBlock = limit.value();
        }
        std::optional<std::uint64_t> generation;
        if (node.options.has("capture.initial_generation")) {
            auto value = requiredPositiveInt64NodeOption(&node.options, "CaptureInputNode", "capture.initial_generation");
            if (!value) return Created::failure(value.error());
            generation = static_cast<std::uint64_t>(value.value());
        }
        auto copy = requiredBoolNodeOption(&node.options, "CaptureInputNode", "capture.copy_video_to_graph");
        if (!copy) return Created::failure(copy.error());
        return Created::success(std::make_unique<CaptureInputNode>(
            node.id, std::move(session.value()), count.value(), copy.value(), audioBlock, generation));
    }
    case MediaNodeKind::RealtimeInput:
        if (!binding || binding->nodeId != node.id || !binding->prepared.valid()) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                ::media::ErrorInfo::notInitialized("RealtimeInput runtime requires prepared node binding"));
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<RealtimeInputNode>(node.id, binding->expectedKind,
                                                std::move(binding->prepared)));
    case MediaNodeKind::RawRtpInput:
    {
        std::optional<MediaRtpIngressBinding> ingressBinding;
        if (node.options.has("rtp.sync_group")) {
            auto group = requiredNodeOption(&node.options, "RawRtpInputNode", "rtp.sync_group");
            auto stream = requiredStreamKindNodeOption(&node.options, "RawRtpInputNode", "rtp.stream_kind");
            if (!group || !stream)
                return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                    !group ? group.error() : stream.error());
            ingressBinding.emplace(MediaRtpIngressBinding{
                MediaAvSyncGroupKey(std::move(group).value()), stream.value()});
        }
        auto requiresPrepared = requiredBoolNodeOption(
            &node.options, "RawRtpInputNode",
            "rtp.prepared_input_required");
        if (!requiresPrepared) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                requiresPrepared.error());
        }
        if (requiresPrepared.value()) {
            if (!binding || binding->nodeId != node.id ||
                binding->expectedKind != MediaPreparedRealtimeInputKind::RawRtp ||
                !binding->prepared.valid()) {
                const bool nodeMatches = binding && binding->nodeId == node.id;
                const bool kindMatches = binding &&
                    binding->expectedKind ==
                        MediaPreparedRealtimeInputKind::RawRtp;
                const bool preparedValid = binding &&
                    binding->prepared.valid();
                return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                    ::media::ErrorInfo::notInitialized(
                        "RawRtpInput runtime requires exact prepared raw RTP binding; node=" +
                        std::to_string(node.id.value) +
                        " binding_present=" + (binding ? "1" : "0") +
                        " node_matches=" + (nodeMatches ? "1" : "0") +
                        " kind_matches=" + (kindMatches ? "1" : "0") +
                        " prepared_valid=" + (preparedValid ? "1" : "0")));
            }
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
                std::make_unique<RawRtpInputNode>(
                    node.id, std::move(binding->prepared), std::move(ingressBinding)));
        }
        if (binding) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "node-owned RawRtpInput rejects prepared binding"));
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<RawRtpInputNode>(node.id, std::move(ingressBinding)));
    }
    case MediaNodeKind::Demux:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<DemuxNode>(node.id));
    case MediaNodeKind::MpegTsDemux:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<MpegTsDemuxNode>(node.id));
    case MediaNodeKind::StreamSplit:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<StreamSplitNode>(node.id));
    case MediaNodeKind::PacketFanout:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<PacketFanoutNode>(node.id));
    case MediaNodeKind::FrameRoute:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<FrameRouteNode>(node.id));
    case MediaNodeKind::VideoDecode: {
        using Created = ::media::Result<std::unique_ptr<MediaRuntimeNode>>;
        auto decoder = createVideoDecoder(node, MediaRuntimeLineageAllocation{});
        if (!decoder) return Created::failure(decoder.error());
        return Created::success(std::move(decoder).value());
    }
    case MediaNodeKind::EncodedVideoOutputFanout:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<EncodedVideoOutputFanoutNode>(node.id));
    case MediaNodeKind::VideoOutputFanout:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<VideoOutputFanoutNode>(node.id));
    case MediaNodeKind::VideoTimestamp:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<VideoTimestampNode>(node.id));
    case MediaNodeKind::HardwareTransfer:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<HardwareTransferNode>(node.id));
    case MediaNodeKind::DecodedVideoStartup:
    case MediaNodeKind::VideoPreparation:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::notInitialized(
                "Video preparation requires its compiler-injected source sync group"));
    case MediaNodeKind::VideoFrameRate:
        return createVideoFrameRateStage(node);
    case MediaNodeKind::VideoFilter: {
        auto execution = MediaVideoFilterExecutionPlanCodec::decode(node.options);
        if (!execution) return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(execution.error());
        const auto timing = execution.value().timing;
        return createVideoLineageStage<VideoFilterNode>(node, mediaVideoFilterLineageIdentity(timing), timing);
    }
    case MediaNodeKind::VideoEncode:
        return createVideoLineageStage<VideoEncodeNode>(node, VideoEncodeNode::generationPurgeIdentity());
    case MediaNodeKind::AudioCodecResolver:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<AudioCodecResolverNode>(node.id));
    case MediaNodeKind::AudioDecode:
        return createAudioLineageStage<AudioDecodeNode>(node);
    case MediaNodeKind::AudioStartupTrim:
        return createAudioStartupTrimStage(node);
    case MediaNodeKind::AudioResample:
        return createAudioLineageStage<AudioResampleNode>(node);
    case MediaNodeKind::AudioEncode:
        return createAudioLineageStage<AudioEncodeNode>(node);
    case MediaNodeKind::PacketSourceConfig:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<PacketSourceConfigNode>(node.id));
    case MediaNodeKind::PacketNormalize:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<PacketNormalizeNode>(node.id));
    case MediaNodeKind::PacketStartGate:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<PacketStartGateNode>(node.id));
    case MediaNodeKind::RtpControlOutput:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaRtpControlOutputNode>(node.id));
    case MediaNodeKind::RtpClockGroup:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<MediaRtpClockGroupNode>(node.id));
    case MediaNodeKind::RtpPacketClockBinder: {
        auto stream = requiredStreamKindNodeOption(
            &node.options, "MediaRtpPacketClockBinderNode", "rtp_clock_binder.stream");
        if (!stream) return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(stream.error());
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaRtpPacketClockBinderNode>(node.id, stream.value()));
    }
    case MediaNodeKind::DemuxPacketClockBinder:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::notInitialized(
                "Demux packet clock binder requires compiler injection"));
    case MediaNodeKind::RtpClockSnapshotFanout:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaRtpClockSnapshotFanoutNode>(node.id));
    case MediaNodeKind::AvStartupCoordinator: {
        return createStartupCoordinator(node, MediaRuntimeLineageAllocation{});
    }
    case MediaNodeKind::AvOutputScheduler:
        if (!protocolOutputAuthority ||
            protocolOutputAuthority->streamSet() !=
                MediaTranscodeStreamSet::AudioVideo) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                ::media::ErrorInfo::notInitialized(
                    "A/V scheduler requires compiler-injected output authority"));
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaAvOutputSchedulerNode>(
                node.id, protocolOutputAuthority));
    case MediaNodeKind::VideoOutputScheduler:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly scheduler requires compiler-injected output authority"));
    case MediaNodeKind::PlaybackEpochBinder:
        return createStartupBinder(node, MediaRuntimeLineageAllocation{});
    case MediaNodeKind::CanonicalInput:
        return createCanonicalInput(node, MediaRuntimeLineageAllocation{});
    case MediaNodeKind::LockedPacketGate:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaLockedPacketGateNode>(node.id));
    case MediaNodeKind::AvBoundReleaseExtractor: {
        auto group = requiredSyncGroup(
            node,
            "MediaAvBoundReleaseExtractorNode",
            "av_bound_release_extractor.sync_group");
        if (!group) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                group.error());
        }
        auto encodedAudioBranch = requiredNodeOption(
            &node.options,
            "MediaAvBoundReleaseExtractorNode",
            "av_bound_release_extractor.audio_branch_mode");
        if (!encodedAudioBranch) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                encodedAudioBranch.error());
        }
        MediaBranchMode audioBranchMode = MediaBranchMode::Drop;
        const bool hasAudioOutput = node.findOutputPort("audio") != nullptr;
        if (!parseMediaBranchMode(encodedAudioBranch.value(), audioBranchMode) ||
            (hasAudioOutput
                ? (audioBranchMode != MediaBranchMode::CopyPacket &&
                   audioBranchMode != MediaBranchMode::TranscodeFrame)
                : audioBranchMode != MediaBranchMode::Drop)) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "MediaAvBoundReleaseExtractorNode requires a planned audio branch mode"));
        }
        if (videoPreparationState) {
            auto capability = MediaAvStartupVideoPreparationCapability::issue(
                videoPreparationState,
                MediaAvStartupVideoPreparationRole::ExtractorFeed);
            if (!capability) {
                return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                    capability.error());
            }
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
                std::make_unique<MediaAvBoundReleaseExtractorNode>(
                    node.id,
                    std::move(group).value(),
                    audioBranchMode,
                    std::move(capability).value()));
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaAvBoundReleaseExtractorNode>(
                node.id, std::move(group).value(), audioBranchMode));
    }
    case MediaNodeKind::ActivatedStartupReleaseSequencer:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::notInitialized(
                "Activation release sequencer requires compiler-issued activation authority"));
    case MediaNodeKind::RtpSourceClockStateAdapter:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaRtpSourceClockStateAdapterNode>(node.id));
    case MediaNodeKind::AvStartupClock:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaAvStartupClockNode>(node.id));
    case MediaNodeKind::SourceClockStateFanout:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaSourceClockStateFanoutNode>(node.id));
    case MediaNodeKind::AudioDriftController:
    {
        auto group = requiredSyncGroup(
            node, "MediaAudioDriftControllerNode",
            "audio_drift_controller.sync_group");
        if (!group) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                group.error());
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaAudioDriftControllerNode>(
                node.id, std::move(group).value()));
    }
    case MediaNodeKind::EncodedAudioCanonicalizer:
    {
        auto group = requiredSyncGroup(
            node, "MediaEncodedAudioCanonicalizerNode", "audio_canonicalizer.sync_group");
        if (!group) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(group.error());
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaEncodedAudioCanonicalizerNode>(
                node.id, std::move(group).value()));
    }
    case MediaNodeKind::ScheduledOutputRouter:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaScheduledOutputRouterNode>(node.id));
    case MediaNodeKind::ProjectMpegTsPlanSource:
    {
        auto decoded = MediaProjectMpegTsPlanSourceNodePlanCodec::decode(node);
        if (!decoded) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                decoded.error());
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaProjectMpegTsPlanSourceNode>(
                node.id, std::move(decoded.value().sessionKey),
                decoded.value().streamSet,
                std::move(decoded.value().outputPlan),
                protocolOutputAuthority));
    }
    case MediaNodeKind::ScheduledTsAccessUnitAdapter:
    {
        auto session = requiredNodeOption(
            &node.options, "MediaScheduledTsAccessUnitAdapterNode",
            "scheduled_ts_adapter.session");
        auto streamSet = requiredNodeOption(
            &node.options, "MediaScheduledTsAccessUnitAdapterNode",
            "scheduled_ts_adapter.stream_set");
        if (!session || !streamSet) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                session ? streamSet.error() : session.error());
        }
        auto decodedStreamSet = MediaTranscodeStreamSetCodec::decode(
            streamSet.value());
        MediaProtocolOutputSessionKey sessionKey(std::move(session).value());
        if (!sessionKey.valid() || !decodedStreamSet) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                decodedStreamSet
                    ? ::media::ErrorInfo::invalidArgument(
                          "Scheduled TS adapter requires an explicit session")
                    : decodedStreamSet.error());
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<MediaScheduledTsAccessUnitAdapterNode>(
                node.id, std::move(sessionKey), decodedStreamSet.value(),
                protocolOutputAuthority));
    }
    case MediaNodeKind::PacketMerge:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<PacketMergeNode>(node.id));
    case MediaNodeKind::FileMux: {
        auto kindValue = requiredNodeOption(
            &node.options, "MediaRuntimeNodeFactory",
            MediaTranscodeOptionKey::MuxSessionKind);
        if (!kindValue) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                kindValue.error());
        }
        auto kind = parseMediaMuxSessionKindOption(kindValue.value());
        if (!kind) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                kind.error());
        }
        if (kind.value() == MediaMuxSessionKind::ProjectMpegTs) {
            auto generationSession =
                std::make_shared<ProjectMpegTsGenerationSessionState>();
            auto generationState =
                std::make_shared<MediaProtocolOutputGenerationState>(
                    std::string(FileMuxNode::generationPurgeIdentity()),
                    generationSession);
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
                std::make_unique<FileMuxNode>(
                    node.id, std::move(generationState),
                    protocolOutputAuthority));
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::make_unique<FileMuxNode>(node.id));
    }
    case MediaNodeKind::FileOutput:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<FileOutputNode>(node.id));
    case MediaNodeKind::SdpWriter:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<SdpWriterNode>(node.id));
    case MediaNodeKind::RtpSdpPublisher:
    {
        auto path = requiredNodeOption(
            &node.options, "MediaRtpSdpPublisherNode", "sdp.path");
        auto streamSet = requiredNodeOption(
            &node.options, "MediaRtpSdpPublisherNode", "sdp.stream_set");
        if (!path || !streamSet) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                path ? streamSet.error() : path.error());
        }
        auto decoded = MediaTranscodeStreamSetCodec::decode(
            streamSet.value());
        if (!decoded) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                decoded.error());
        }
        auto publisher = MediaRtpSdpPublisherNode::create(
            node.id, decoded.value(), std::move(path).value(),
            protocolOutputAuthority,
            std::make_unique<MediaPlatformAtomicFileReplacePort>());
        return publisher
            ? ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
                  std::move(publisher).value())
            : ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                  publisher.error());
    }
    case MediaNodeKind::DatagramTransportPlanSource:
    {
        auto decoded =
            MediaDatagramTransportPlanSourceNodePlanCodec::decode(node);
        if (!decoded || !protocolOutputAuthority || !storageWakeups) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                decoded ? ::media::ErrorInfo::notInitialized(
                              "Datagram transport plan source requires output authority and storage notification plan")
                        : decoded.error());
        }
        const auto& tsProducer = decoded.value().encode().deployment.resources.mpegTsProducer;
        if (tsProducer && !tsProducer->muxQueueStorage)
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                ::media::ErrorInfo::notInitialized("TS runtime registration requires final graph storage admission"));
        auto created = MediaDatagramTransportPlanSourceNode::create(
            node.id, std::move(decoded).value(), protocolOutputAuthority, *storageWakeups);
        return created
            ? ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
                  std::move(created).value())
            : ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                  created.error());
    }
    case MediaNodeKind::RtpDatagramMaterializer:
    {
        auto decoded = MediaRtpDatagramMaterializerNodePlanCodec::decode(node);
        if (!decoded || !protocolOutputAuthority) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                decoded ? ::media::ErrorInfo::notInitialized(
                              "RTP materializer requires output authority")
                        : decoded.error());
        }
        auto session = createGenerationSession<MediaRtpMaterializerGenerationSession>(node, generationStorage);
        if (!session) return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(session.error());
        MediaRtpDatagramMaterializerNodeDependencies dependencies{
            protocolOutputAuthority,
            std::make_unique<ScheduledRtpPacketizerSessionFactory>()};
        auto created = MediaRtpDatagramMaterializerNode::create(
            node.id, std::move(decoded.value().sessionKey),
            std::move(decoded.value().output), std::move(decoded.value().sdp),
            std::move(dependencies), std::move(session).value());
        return created
            ? ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
                  std::move(created).value())
            : ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                  created.error());
    }
    case MediaNodeKind::MpegTsDatagramMaterializer:
    {
        if (!protocolOutputAuthority) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                ::media::ErrorInfo::notInitialized(
                    "MPEG-TS materializer requires output authority"));
        }
        auto session = createGenerationSession<MediaMpegTsMaterializerGenerationSession>(node, generationStorage);
        if (!session) return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(session.error());
        auto created = MediaMpegTsDatagramMaterializerNode::create(
            node.id, protocolOutputAuthority, std::move(session).value());
        return created
            ? ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
                  std::move(created).value())
            : ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                  created.error());
    }
    case MediaNodeKind::ScheduledDatagramSender:
    {
        if (!serviceScopeArbiter) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                ::media::ErrorInfo::notInitialized(
                    "scheduled datagram sender requires its injected service scope arbiter"));
        }
        auto session = requiredNodeOption(
            &node.options, "MediaScheduledDatagramSenderNode",
            "scheduled_datagram_sender.session");
        auto streamSet = requiredNodeOption(
            &node.options, "MediaScheduledDatagramSenderNode",
            "scheduled_datagram_sender.stream_set");
        if (!session || !streamSet) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                session ? streamSet.error() : session.error());
        }
        auto decoded = MediaTranscodeStreamSetCodec::decode(streamSet.value());
        MediaProtocolOutputSessionKey sessionKey(std::move(session).value());
        if (!decoded || !protocolOutputAuthority || !sessionKey.valid()) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                ::media::ErrorInfo::notInitialized(
                    "scheduled datagram sender requires decoded output authority"));
        }
        auto socketRuntime = MediaSocketRuntime::create();
        if (!socketRuntime) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                socketRuntime.error());
        }
#ifdef _WIN32
        auto portFactory =
            std::make_unique<MediaWindowsDatagramTransmitPortFactory>(
                std::move(socketRuntime).value());
#else
        auto portFactory =
            std::make_unique<MediaLinuxDatagramTransmitPortFactory>(
                std::move(socketRuntime).value());
#endif
        MediaScheduledDatagramSenderNodeDependencies dependencies{
            protocolOutputAuthority, std::move(portFactory)};
        auto created = MediaScheduledDatagramSenderNode::create(
            node.id, std::move(sessionKey), decoded.value(),
            std::move(dependencies));
        if (!created) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                created.error());
        }
        auto bound = created.value()->bindServiceScopeArbiter(serviceScopeArbiter);
        if (!bound) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(bound.error());
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::move(created).value());
    }
    case MediaNodeKind::DatagramShaper:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::unsupported(
                "DatagramShaper node kind is reserved; pacing is owned by ScheduledDatagramSender"));
    case MediaNodeKind::MpegTsRtpSdpPublisher:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::notInitialized(
                "MP2T SDP publisher requires compiler-injected sync-group runtime"));
    case MediaNodeKind::EofBarrier:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<EofBarrierNode>(node.id));
    case MediaNodeKind::Flush:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<FlushNode>(node.id));
    case MediaNodeKind::Finalize:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<FinalizeNode>(node.id));
    case MediaNodeKind::ControlSignal:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<ControlSignalNode>(node.id));
    case MediaNodeKind::CodecResolver:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<CodecResolverNode>(node.id));
    case MediaNodeKind::MetadataProbe:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<MetadataProbeNode>(node.id));
    case MediaNodeKind::DebugDump:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<DebugDumpNode>(node.id));
    case MediaNodeKind::TraceProbe:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(std::make_unique<TraceProbeNode>(node.id));
    default:
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::unsupported("MediaRuntimeNodeFactory unsupported node kind"));
    }
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::createCanonicalInput(
    const MediaNode& node, MediaLineageAllocationScope allocation)
{
    using Result = ::media::Result<std::unique_ptr<MediaRuntimeNode>>;
    if (node.kind != MediaNodeKind::CanonicalInput)
        return Result::failure(::media::ErrorInfo::invalidArgument("Canonical input storage requires its actual node"));
    auto storage = MediaStartupSharedObjectPlanner::plan(
        MediaStartupSharedObjectRole::Envelope, std::move(allocation));
    if (!storage) return Result::failure(storage.error());
    return Result::success(std::make_unique<MediaCanonicalInputNode>(node.id, std::move(storage).value()));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::createStartupBinder(
    const MediaNode& node, MediaLineageAllocationScope allocation)
{
    using Result = ::media::Result<std::unique_ptr<MediaRuntimeNode>>;
    if (node.kind != MediaNodeKind::PlaybackEpochBinder)
        return Result::failure(::media::ErrorInfo::invalidArgument("Startup binder requires its planned node kind"));
    auto group = requiredSyncGroup(node, "MediaPlaybackEpochBinderNode", "playback_epoch_binder.sync_group");
    if (!group) return Result::failure(group.error());
    auto release = MediaStartupSharedObjectPlanner::plan(MediaStartupSharedObjectRole::ReleaseTransaction, allocation);
    if (!release) return Result::failure(release.error());
    auto control = MediaStartupSharedObjectPlanner::plan(MediaStartupSharedObjectRole::ControlTransaction, std::move(allocation));
    if (!control) return Result::failure(control.error());
    return Result::success(std::make_unique<MediaPlaybackEpochBinderNode>(
        node.id, std::move(group).value(), std::move(release).value(), std::move(control).value()));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::createStartupCoordinator(
    const MediaNode& node, MediaLineageAllocationScope allocation)
try {
    using Result = ::media::Result<std::unique_ptr<MediaRuntimeNode>>;
    auto prepared = prepareMediaAvStartupCoordinatorNode(node, std::move(allocation));
    if (!prepared) return Result::failure(prepared.error());
    return Result::success(std::make_unique<MediaAvStartupCoordinatorNode>(node.id, std::move(prepared).value()));
} catch (const std::bad_alloc&) {
    return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
        ::media::ErrorInfo::allocationFailed("Startup coordinator preparation allocation failed"));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::createDecodedVideoStartup(
    const MediaNode& node, std::shared_ptr<MediaAvSyncGroupRuntime> group,
    std::shared_ptr<MediaPreparationMemoryResource> allocation)
{
    using Result = ::media::Result<std::unique_ptr<MediaRuntimeNode>>;
    auto identity = requiredNodeOption(&node.options, "MediaDecodedVideoStartupNode",
        "decoded_video_startup.source_identity");
    auto generation = requiredPositiveInt64NodeOption(&node.options, "MediaDecodedVideoStartupNode",
        "decoded_video_startup.initial_generation");
    if (!identity) return Result::failure(identity.error());
    if (!generation) return Result::failure(generation.error());
    if (node.kind != MediaNodeKind::DecodedVideoStartup || !allocation || !group || !group->clock() ||
        group->plan().startup.videoIdentity != std::optional<std::string>{identity.value()} ||
        group->plan().startup.videoReadiness != MediaVideoStartupReadiness::DecodedPresentationSpan)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Decoded startup requires its original source group and display readiness"));
    auto storage = MediaStartupSharedObjectPlanner::plan(
        MediaStartupSharedObjectRole::Envelope, MediaPreparedLineageAllocation{allocation});
    if (!storage) return Result::failure(storage.error());
    return Result::success(std::make_unique<MediaDecodedVideoStartupNode>(
        node.id, std::move(group), std::move(allocation), std::move(storage).value(), std::move(identity).value(),
        static_cast<std::uint64_t>(generation.value())));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>> MediaRuntimeNodeFactory::createVideoPreparation(
    const MediaNode& node, std::shared_ptr<MediaAvSyncGroupRuntime> group,
    const std::shared_ptr<MediaAvStartupVideoPreparationState>& preparation,
    MediaLineageAllocationScope allocation)
{
    using Result = ::media::Result<std::unique_ptr<MediaRuntimeNode>>;
    if (node.kind != MediaNodeKind::VideoPreparation || !group || !preparation ||
        preparation->snapshot().groupKey != group->key() ||
        node.options.value("video.startup_preparation.owner") != "1")
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video preparation requires its unique source owner and runtime dependencies"));
    const auto productName = node.options.value("video.preparation.frame_product");
    MediaVideoFrameLineageProduct product;
    if (productName == "canonical_interval") product = MediaVideoFrameLineageProduct::CanonicalInterval;
    else if (productName == "source_display_point") product = MediaVideoFrameLineageProduct::SourceDisplayPoint;
    else return Result::failure(::media::ErrorInfo::invalidArgument(
        "Video preparation requires an explicit planned frame lineage product"));
    const bool prepared = std::holds_alternative<MediaPreparedLineageAllocation>(allocation);
    if (prepared != (product == MediaVideoFrameLineageProduct::SourceDisplayPoint) ||
        !MediaLineageAllocator<MediaBufferRef>{allocation}.resource() ||
        (prepared ? group->plan().startup.videoReadiness != MediaVideoStartupReadiness::DecodedPresentationSpan
                  : !mediaVideoStartupUsesFrameRate(group->plan().startup.videoReadiness)))
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video preparation allocation domain differs from its source readiness"));
    if (auto valid = MediaOutputReservationStoragePlanner::validate(preparation->reservationStorage(), allocation); !valid)
        return Result::failure(valid.error());
    auto capability = MediaAvStartupVideoPreparationCapability::issue(
        preparation, MediaAvStartupVideoPreparationRole::OutputReadiness);
    if (!capability) return Result::failure(capability.error());
    return Result::success(std::make_unique<VideoPreparationNode>(
        node.id, std::move(group), std::move(capability).value(), product));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>>
MediaRuntimeNodeFactory::createActivatedStartupReleaseSequencer(
    const MediaNode& node,
    MediaPlaybackEpochActivationCapability capability,
    const std::shared_ptr<MediaAvStartupVideoPreparationState>&
        videoPreparationState)
{
    if (node.kind != MediaNodeKind::ActivatedStartupReleaseSequencer) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Activation release sequencer factory requires the sequencer node kind"));
    }
    auto group = requiredSyncGroup(
        node, "MediaActivatedStartupReleaseSequencerNode",
        "activated_startup_release_sequencer.sync_group");
    if (!group) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            group.error());
    }
    auto outputLead = requiredPositiveInt64NodeOption(
        &node.options, "MediaActivatedStartupReleaseSequencerNode",
        "activated_startup_release_sequencer.output_lead_ns");
    if (!outputLead) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            outputLead.error());
    }
    std::optional<MediaAvStartupVideoPreparationCapability> preparation;
    if (videoPreparationState) {
        auto issued = MediaAvStartupVideoPreparationCapability::issue(
            videoPreparationState,
            MediaAvStartupVideoPreparationRole::SequencerActivation);
        if (!issued) {
            return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
                issued.error());
        }
        preparation.emplace(std::move(issued).value());
    }
    return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
        std::make_unique<MediaActivatedStartupReleaseSequencerNode>(
            node.id, std::move(group).value(), std::move(capability),
            MediaRunningTime::fromNanoseconds(outputLead.value()),
            std::move(preparation)));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>>
MediaRuntimeNodeFactory::createVideoOutputScheduler(
    const MediaNode& node,
    std::shared_ptr<MediaProtocolOutputRuntimeAuthority> authority)
{
    if (node.kind != MediaNodeKind::VideoOutputScheduler || !authority ||
        authority->streamSet() != MediaTranscodeStreamSet::VideoOnly) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly scheduler factory requires its exact output authority"));
    }
    auto videoAuthority =
        std::dynamic_pointer_cast<MediaVideoProtocolOutputRuntimeAuthority>(
            std::move(authority));
    if (!videoAuthority) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly scheduler requires the fixed-generation video authority"));
    }
    return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
        std::make_unique<MediaVideoOutputSchedulerNode>(
            node.id, std::move(videoAuthority)));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>>
MediaRuntimeNodeFactory::createMpegTsRtpSdpPublisher(
    const MediaNode& node,
    std::shared_ptr<MediaProtocolOutputRuntimeAuthority> authority)
{
    if (node.kind != MediaNodeKind::MpegTsRtpSdpPublisher) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MP2T SDP publisher factory requires its exact node kind"));
    }
    auto session = requiredNodeOption(
        &node.options, "MediaMpegTsRtpSdpPublisherNode",
        "mpegts_rtp_sdp.session");
    auto streamSet = requiredNodeOption(
        &node.options, "MediaMpegTsRtpSdpPublisherNode",
        "mpegts_rtp_sdp.stream_set");
    if (!session || !streamSet) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            session ? streamSet.error() : session.error());
    }
    auto decodedStreamSet = MediaTranscodeStreamSetCodec::decode(
        streamSet.value());
    MediaProtocolOutputSessionKey sessionKey(std::move(session).value());
    if (!authority || !sessionKey.valid() || !decodedStreamSet ||
        authority->sessionKey() != sessionKey ||
        (decodedStreamSet &&
         authority->streamSet() != decodedStreamSet.value())) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::notInitialized(
                "MP2T SDP publisher requires the exact output authority"));
    }
    try {
        auto created = MediaMpegTsRtpSdpPublisherNode::create(
            node.id, std::move(sessionKey), decodedStreamSet.value(),
            std::move(authority),
            std::make_unique<MediaPlatformAtomicFileReplacePort>());
        if (!created) {
            return ::media::Result<
                std::unique_ptr<MediaRuntimeNode>>::failure(
                created.error());
        }
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
            std::move(created).value());
    } catch (const std::bad_alloc&) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::allocationFailed(
                "MP2T SDP publisher production dependencies"));
    }
}

::media::Result<std::unique_ptr<MediaRuntimeNode>>
MediaRuntimeNodeFactory::createDemuxPacketClockBinder(
    const MediaNode& node,
    const MediaDecodedDemuxPacketClockBinderNodePlan& decoded,
    std::shared_ptr<MediaDemuxTimestampClockMapper> mapper,
    std::shared_ptr<MediaAvSyncGroupRuntime> syncGroup)
{
    if (node.kind != MediaNodeKind::DemuxPacketClockBinder ||
        !mapper || !syncGroup || !syncGroup->clock()) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Demux packet clock binder injection requires its exact node, mapper, and sync group"));
    }
    const MediaRational expected =
        decoded.stream == MediaScheduledStream::Video
        ? mapper->config().videoTimeBase
        : mapper->config().audioTimeBase;
    if (decoded.groupKey != syncGroup->key() ||
        decoded.mapper != mapper->config() ||
        decoded.streamTimeBase.num != expected.num ||
        decoded.streamTimeBase.den != expected.den) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Demux packet clock binder injection disagrees with the planner product"));
    }
    return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
        std::make_unique<MediaDemuxPacketClockBinderNode>(
            node.id,
            decoded.stream,
            expected,
            decoded.firstPacket,
            std::move(mapper),
            std::move(syncGroup)));
}

::media::Result<std::unique_ptr<MediaRuntimeNode>>
MediaRuntimeNodeFactory::createContinuousAggregateNode(
    const MediaNode& node, MediaAvAggregateRuntimeDependencies dependencies)
{
    if (node.kind != MediaNodeKind::AvContinuousAggregate || !dependencies.aggregatePlan) {
        return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::failure(
            ::media::ErrorInfo::invalidArgument("Continuous aggregate requires its planned node and dependencies"));
    }
    return ::media::Result<std::unique_ptr<MediaRuntimeNode>>::success(
        std::make_unique<MediaAvContinuousAggregateNode>(node.id, std::move(dependencies)));
}

::media::Result<MediaRuntimeGenerationPurgeRegistration>
MediaRuntimeNodeFactory::generationPurgeRegistrationForSource(
    MediaRuntimeNode& runtime, const MediaAvSyncGroupKey& groupKey)
{
    auto* aggregate = dynamic_cast<MediaAvContinuousAggregateNode*>(&runtime);
    auto target = aggregate ? aggregate->sourcePurgeTarget(groupKey) : nullptr;
    if (!target) {
        return ::media::Result<MediaRuntimeGenerationPurgeRegistration>::failure(
            ::media::ErrorInfo::invalidArgument("Aggregate purge requires a planned source domain"));
    }
    return ::media::Result<MediaRuntimeGenerationPurgeRegistration>::success({
        MediaAvGenerationParticipant::CanonicalLineage,
        {"aggregate_source", std::move(target)}});
}

std::optional<MediaRuntimeGenerationPurgeRegistration>
MediaRuntimeNodeFactory::generationPurgeRegistration(
    MediaRuntimeNode& runtime)
{
    if (auto* transfer = dynamic_cast<HardwareTransferNode*>(&runtime);
        transfer && transfer->generationPurgeTarget()) {
        return MediaRuntimeGenerationPurgeRegistration{
            MediaAvGenerationParticipant::CanonicalLineage,
            {std::string(HardwareTransferNode::generationPurgeIdentity()), transfer->generationPurgeTarget()}};
    }
    if (auto* raw = dynamic_cast<RawRtpInputNode*>(&runtime);
        raw && raw->generationPurgeTarget()) {
        return MediaRuntimeGenerationPurgeRegistration{
            MediaAvGenerationParticipant::CanonicalLineage,
            {std::string(raw->generationPurgeIdentity()), raw->generationPurgeTarget()}};
    }
    if (auto* binder = dynamic_cast<MediaRtpPacketClockBinderNode*>(&runtime)) {
        return MediaRuntimeGenerationPurgeRegistration{
            MediaAvGenerationParticipant::CanonicalLineage,
            {std::string(binder->generationPurgeIdentity()), binder->generationPurgeTarget()}};
    }
    if (auto* binder =
            dynamic_cast<MediaDemuxPacketClockBinderNode*>(&runtime)) {
        return MediaRuntimeGenerationPurgeRegistration{
            MediaAvGenerationParticipant::CanonicalLineage,
            {std::string(binder->generationPurgeIdentity()),
             binder->generationPurgeTarget()}};
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<MediaAvStartupCoordinatorNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<VideoDecodeNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<MediaDecodedVideoStartupNode>(
                runtime, MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<VideoPreparationNode>(
                runtime, MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<VideoFrameRateNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<VideoFilterNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<VideoEncodeNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<AudioDecodeNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<MediaAudioStartupTrimNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<AudioResampleNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<AudioEncodeNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<
                MediaEncodedAudioCanonicalizerNode>(
                runtime,
                MediaAvGenerationParticipant::CanonicalLineage)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<MediaAudioDriftControllerNode>(
                runtime,
                MediaAvGenerationParticipant::AudioCorrection)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<MediaAvOutputSchedulerNode>(
                runtime,
                MediaAvGenerationParticipant::Scheduler)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<MediaDatagramTransportPlanSourceNode>(
                runtime,
                MediaAvGenerationParticipant::DatagramTransportPlan)) {
        return registration;
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<MediaProjectMpegTsPlanSourceNode>(
                runtime,
                MediaAvGenerationParticipant::ProjectMpegTsOutput)) {
        return registration;
    }
    if (auto registration = fixedGenerationPurgeRegistration<MediaScheduledDatagramSenderNode>(
            runtime, MediaAvGenerationParticipant::DatagramSender)) return registration;
    if (auto registration = fixedGenerationPurgeRegistration<MediaRtpSdpPublisherNode>(
            runtime, MediaAvGenerationParticipant::ProtocolDescription)) return registration;
    if (auto registration = fixedGenerationPurgeRegistration<MediaMpegTsRtpSdpPublisherNode>(
            runtime, MediaAvGenerationParticipant::ProtocolDescription)) return registration;
    if (auto registration = fixedGenerationPurgeRegistration<MediaMpegTsDatagramMaterializerNode>(
            runtime, MediaAvGenerationParticipant::ProjectMpegTsOutput)) return registration;
    if (auto* materializer = dynamic_cast<MediaRtpDatagramMaterializerNode*>(&runtime)) {
        return MediaRuntimeGenerationPurgeRegistration{
            materializer->scheduledStream() == MediaScheduledStream::Video
                ? MediaAvGenerationParticipant::RtpVideoOutput : MediaAvGenerationParticipant::RtpAudioOutput,
            {std::string(materializer->generationPurgeIdentity()), materializer->generationPurgeTarget()}};
    }
    if (auto registration =
            fixedGenerationPurgeRegistration<
                MediaScheduledTsAccessUnitAdapterNode>(
                runtime,
                MediaAvGenerationParticipant::ProjectMpegTsOutput)) {
        return registration;
    }
    if (auto* mux = dynamic_cast<FileMuxNode*>(&runtime)) {
        auto target = mux->generationPurgeTarget();
        if (target) {
            return MediaRuntimeGenerationPurgeRegistration{
                MediaAvGenerationParticipant::ProjectMpegTsOutput,
                {std::string(FileMuxNode::generationPurgeIdentity()),
                 std::move(target)}};
        }
    }
    return std::nullopt;
}

bool MediaRuntimeNodeFactory::supported(MediaNodeKind kind) noexcept
{
    switch (kind) {
    case MediaNodeKind::FileInput:
    case MediaNodeKind::RealtimeInput:
    case MediaNodeKind::CaptureInput:
    case MediaNodeKind::RawRtpInput:
    case MediaNodeKind::Demux:
    case MediaNodeKind::MpegTsDemux:
    case MediaNodeKind::StreamSplit:
    case MediaNodeKind::PacketFanout:
    case MediaNodeKind::FrameRoute:
    case MediaNodeKind::VideoDecode:
    case MediaNodeKind::EncodedVideoOutputFanout:
    case MediaNodeKind::VideoOutputFanout:
    case MediaNodeKind::VideoTimestamp:
    case MediaNodeKind::HardwareTransfer:
    case MediaNodeKind::DecodedVideoStartup:
    case MediaNodeKind::VideoPreparation:
    case MediaNodeKind::VideoFrameRate:
    case MediaNodeKind::VideoFilter:
    case MediaNodeKind::VideoEncode:
    case MediaNodeKind::AudioCodecResolver:
    case MediaNodeKind::AudioDecode:
    case MediaNodeKind::AudioStartupTrim:
    case MediaNodeKind::AudioResample:
    case MediaNodeKind::AudioEncode:
    case MediaNodeKind::PacketSourceConfig:
    case MediaNodeKind::PacketNormalize:
    case MediaNodeKind::PacketStartGate:
    case MediaNodeKind::RtpControlOutput:
    case MediaNodeKind::RtpClockGroup:
    case MediaNodeKind::RtpPacketClockBinder:
    case MediaNodeKind::DemuxPacketClockBinder:
    case MediaNodeKind::RtpClockSnapshotFanout:
    case MediaNodeKind::AvStartupCoordinator:
    case MediaNodeKind::AvOutputScheduler:
    case MediaNodeKind::ContinuousAudioAggregate:
    case MediaNodeKind::AvContinuousAggregate:
    case MediaNodeKind::VideoOutputScheduler:
    case MediaNodeKind::PlaybackEpochBinder:
    case MediaNodeKind::CanonicalInput:
    case MediaNodeKind::LockedPacketGate:
    case MediaNodeKind::AvBoundReleaseExtractor:
    case MediaNodeKind::ActivatedStartupReleaseSequencer:
    case MediaNodeKind::RtpSourceClockStateAdapter:
    case MediaNodeKind::AvStartupClock:
    case MediaNodeKind::SourceClockStateFanout:
    case MediaNodeKind::AudioDriftController:
    case MediaNodeKind::EncodedAudioCanonicalizer:
    case MediaNodeKind::ScheduledOutputRouter:
    case MediaNodeKind::ProjectMpegTsPlanSource:
    case MediaNodeKind::ScheduledTsAccessUnitAdapter:
    case MediaNodeKind::PacketMerge:
    case MediaNodeKind::FileMux:
    case MediaNodeKind::FileOutput:
    case MediaNodeKind::SdpWriter:
    case MediaNodeKind::ScheduledDatagramSender:
    case MediaNodeKind::DatagramShaper:
    case MediaNodeKind::RtpDatagramMaterializer:
    case MediaNodeKind::MpegTsDatagramMaterializer:
    case MediaNodeKind::DatagramTransportPlanSource:
    case MediaNodeKind::RtpSdpPublisher:
    case MediaNodeKind::MpegTsRtpSdpPublisher:
    case MediaNodeKind::EofBarrier:
    case MediaNodeKind::Flush:
    case MediaNodeKind::Finalize:
    case MediaNodeKind::ControlSignal:
    case MediaNodeKind::CodecResolver:
    case MediaNodeKind::MetadataProbe:
    case MediaNodeKind::DebugDump:
    case MediaNodeKind::TraceProbe:
        return true;
    default:
        return false;
    }
}

} // namespace media::ffmpeg::graph
