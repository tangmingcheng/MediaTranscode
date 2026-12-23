#include "MediaPacketPresentationResourcePlanner.h"
#include "MediaPacketPresentationSource.h"
#include "MediaCompositionProducerHolderPlanner.h"
#include "MediaGraphFrameCreditContractPlanner.h"
#include "MediaGraphPayloadProducerRegistryCompiler.h"
#include "MediaPreparedFrameWrapperStoragePlanner.h"
#include "MediaSourceFrameOwnershipStoragePlanner.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <array>
#include <limits>

namespace media::ffmpeg::graph {
Result<MediaPacketPresentationResources> MediaPacketPresentationResourcePlanner::plan(
    const MediaGraph& graph, const MediaPacketPresentationSource& source,
    MediaNodeId packet, MediaNodeId decoder, MediaNodeId filter, std::uint64_t displayResidence)
{
    using Plan = Result<MediaPacketPresentationResources>;
    using Math = MediaCheckedArithmetic;
    constexpr auto video = MediaStreamKind::Video;
    constexpr auto frame = MediaPayloadKind::Frame;
    const auto* envelope = source.payload.find(video);
    const auto producer = source.input.mpegTs ? MediaNodeKind::MpegTsDemux : MediaNodeKind::RawRtpInput;
    const auto& stages = source.video;
    const auto* decoded = graph.findNode(decoder);
    const auto* isolated = graph.findNode(filter);
    const auto* input = graph.findNode(packet);
    if (!envelope || !input || input->kind != producer || !decoded || !isolated ||
        decoded->kind != MediaNodeKind::VideoDecode || isolated->kind != MediaNodeKind::VideoFilter ||
        !displayResidence || !stages.decoderOwnershipStorage || !stages.preparedFilterSurfaceBytes ||
        !stages.filterReadiness || !std::holds_alternative<MediaSynchronousFrameProducerFacts>(*stages.filterReadiness))
        return Plan::failure(ErrorInfo::notInitialized("Incomplete display producer facts"));
    auto refs = mediaVideoFrameProducerMaximumExtendedReferences(*stages.filterReadiness);
    if (!refs) return Plan::failure(ErrorInfo::unsupported("Display filter has no reference bound"));
    auto geometry = MediaVideoFrameOwnershipStoragePlanner::plan({
        *refs, true, MediaVideoFrameReadiness::Kind::Completed});
    if (!geometry) return Plan::failure(geometry.error());
    auto holders = MediaCompositionProducerHolderPlanner::planVideo(stages, source.timing,
        source.payload.maximumPayloadsPerInputCompletion);
    if (!holders) return Plan::failure(holders.error());
    const auto residence = [&](MediaNodeKind kind, MediaPayloadKind payload) {
        return MediaCompositionProducerResidencePlanner::plan(holders.value(), kind, video, payload,
            {0, source.acquiringPackets});
    };
    auto packets = residence(input->kind, MediaPayloadKind::Packet);
    auto frames = residence(decoded->kind, frame);
    auto copies = residence(isolated->kind, frame);
    if (!packets) return Plan::failure(packets.error());
    if (!frames) return Plan::failure(frames.error());
    if (!copies) return Plan::failure(copies.error());

    // A blocked start gate retains its publication separately from both FIFO edges.
    auto packetCount = Math::add(packets.value().minimumProgressObjects, source.requireKeyFrame ? 1 : 0,
        "display packet gate");
    if (!packetCount) return Plan::failure(packetCount.error());
    for (const auto& edge : graph.edges()) {
        if (edge.payloadKind != MediaPayloadKind::Packet) continue;
        packetCount = Math::add(packetCount.value(), edge.policy.queuePolicy.capacity, "display packet FIFO");
        if (!packetCount) return Plan::failure(packetCount.error());
    }
    auto packetBytes = Math::multiply(packetCount.value(), envelope->maximumPayloadBytes, "display packet bytes");
    if (!packetBytes) return Plan::failure(packetBytes.error());
    // Filter pending input is outside the decoder FIFO. Display residence includes the sink FIFO.
    auto decoderCount = Math::add(frames.value().minimumProgressObjects,
        source.edges.synchronizedVideoFrame.queuePolicy.capacity, "display decoded frame FIFO");
    if (!decoderCount) return Plan::failure(decoderCount.error());
    decoderCount = Math::add(decoderCount.value(), 1, "display filter pending input");
    if (!decoderCount) return Plan::failure(decoderCount.error());
    auto filterCount = Math::add(copies.value().minimumProgressObjects, displayResidence, "display surface owners");
    if (!filterCount) return Plan::failure(filterCount.error());
    auto owners = MediaSourceFrameOwnershipStoragePlanner::plan(*stages.decoderOwnershipStorage,
        geometry.value(), decoderCount.value(), filterCount.value());
    if (!owners) return Plan::failure(owners.error());
    auto frameCount = Math::add(decoderCount.value(), filterCount.value(), "display frame wrappers");
    if (!frameCount) return Plan::failure(frameCount.error());
    auto wrappers = MediaPreparedFrameWrapperStoragePlanner::hardwareWrapperBytes(frameCount.value());
    if (!wrappers) return Plan::failure(wrappers.error());
    auto bootstrap = MediaPreparationMemoryResource::bootstrapStorageBytes();
    if (!bootstrap) return Plan::failure(bootstrap.error());
    auto storage = Math::add(owners.value().bytes, wrappers.value(), "display frame reference owners");
    if (!storage) return Plan::failure(storage.error());
    storage = Math::add(storage.value(), bootstrap.value(), "display reference resource");
    if (!storage) return Plan::failure(storage.error());
    if (storage.value() > std::numeric_limits<std::size_t>::max())
        return Plan::failure(ErrorInfo::invalidArgument("Display references exceed address space"));

    auto decodeCredit = MediaGraphFrameCreditContractPlanner::plan(*decoded, video, source.decoderSurfaceBytes);
    if (!decodeCredit) return Plan::failure(decodeCredit.error());
    auto copyCredit = MediaGraphFrameCreditContractPlanner::plan(*isolated, video, *stages.preparedFilterSurfaceBytes);
    if (!copyCredit) return Plan::failure(copyCredit.error());
    const std::array<MediaGraphPayloadProducerFact, 3> facts{{
        {packet, video, MediaPayloadKind::Packet, envelope->maximumPayloadBytes, std::nullopt, envelope->authority},
        {decoder, video, frame, source.decoderSurfaceBytes, decodeCredit.value(), "prepared-decoder-surface"},
        {filter, video, frame, *stages.preparedFilterSurfaceBytes, copyCredit.value(), "prepared-filter-surface"}}};
    auto objects = Math::add(packetCount.value(), frameCount.value(), "display payload objects");
    if (!objects) return Plan::failure(objects.error());
    auto credits = MediaGraphPayloadProducerRegistryCompiler::compile(graph, facts, packetBytes.value(), objects.value(), {});
    if (!credits) return Plan::failure(credits.error());
    MediaThreadingPolicy workers{};
    workers.mode = MediaThreadingMode::PerNodeWorker;
    workers.maxWorkerThreads = graph.nodes().size();
    return Plan::success({std::move(credits).value(), static_cast<std::size_t>(storage.value()), workers});
}
} // namespace media::ffmpeg::graph
