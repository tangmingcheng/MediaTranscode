#include "internal/graph/planner/realtime/MediaVideoDisplayGridStoragePlanner.h"
#include "internal/graph/runtime/buffer/MediaVideoDecodeBuffer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegBufferFactory.h"
#include "internal/graph/runtime/resource/MediaPmrContainerGeometry.h"
#include "internal/graph/runtime/resource/MediaSharedAllocationGeometryProbe.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/sync/MediaCanonicalLineage.h"
#include "internal/graph/sync/MediaCanonicalVideoFrameBuffer.h"
#include "internal/graph/sync/lineage/MediaVideoFrameRateState.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <algorithm>
#include <new>

namespace media::ffmpeg::graph {
namespace {
using Bytes = ::media::Result<std::uint64_t>;

template<class T>
auto arrayControl()
{
    using Allocator = std::allocator<T>;
    return probeMediaAllocatedDeleterControlGeometry<T*,
        typename MediaImmutableArray<T>::template AllocationDeleter<Allocator>, Allocator>();
}

bool reaches(const MediaGraphPayloadResidence& projection, MediaNodeId node)
{
    const auto& nodes = projection.reachableNodes;
    return std::find(nodes.begin(), nodes.end(), node) != nodes.end();
}

::media::Result<MediaNodeId> uniqueStage(const MediaGraph& graph, const MediaGraphPayloadResidence& upstream,
                                        MediaNodeKind kind)
{
    using R = ::media::Result<MediaNodeId>;
    std::optional<MediaNodeId> match;
    for (auto id : upstream.reachableNodes) {
        if (graph.findNode(id)->kind != kind) continue;
        if (match) return R::failure(::media::ErrorInfo::invalidArgument("Ambiguous display grid codec owner"));
        match = id;
    }
    if (!match) return R::failure(::media::ErrorInfo::invalidArgument("Display grid codec owner is absent"));
    return R::success(*match);
}
} // namespace

Bytes MediaVideoDisplayGridStoragePlanner::plan(const MediaGraph& graph, MediaNodeId rate,
    const MediaVideoDisplayGridPlan& grid, const MediaGraphPayloadResidenceFacts& holders,
    std::span<const MediaVideoRegistryResidence> registries)
try {
    std::optional<MediaNodeId> binder;
    for (const auto& node : graph.nodes()) {
        if (node.kind != MediaNodeKind::RtpPacketClockBinder ||
            node.options.value("rtp_clock_binder.sync_group") != grid.outputIdentity ||
            node.options.value("rtp_clock_binder.stream") != "video") continue;
        if (binder || node.options.value("rtp_clock_binder.video_timing_product") != "source_presentation")
            return Bytes::failure(::media::ErrorInfo::invalidArgument("Inconsistent RTP display grid binder"));
        binder = node.id;
    }
    if (!binder) return Bytes::failure(::media::ErrorInfo::invalidArgument("Display grid RTP binder is absent"));
    const auto residence = [&](MediaNodeId id, MediaPayloadKind payload) {
        return MediaGraphPayloadResidencePlanner::plan(graph, {id, MediaStreamKind::Video, payload}, holders);
    };
    // Only the validated startup events carry the compressed batch across
    // clock activation. Do not substitute the ordinary event queue size.
    auto packets = residence(*binder, MediaPayloadKind::Packet);
    if (!packets) return Bytes::failure(packets.error());
    auto decoder = uniqueStage(graph, packets.value(), MediaNodeKind::VideoDecode);
    if (!decoder) return Bytes::failure(decoder.error());
    auto pictures = residence(decoder.value(), MediaPayloadKind::Frame);
    if (!pictures) return Bytes::failure(pictures.error());
    if (!reaches(pictures.value(), rate)) return Bytes::failure(::media::ErrorInfo::invalidArgument(
        "Decoded picture retention does not reach its display grid"));
    auto frames = residence(rate, MediaPayloadKind::Frame);
    if (!frames) return Bytes::failure(frames.error());
    auto encoder = uniqueStage(graph, frames.value(), MediaNodeKind::VideoEncode);
    if (!encoder) return Bytes::failure(encoder.error());
    auto encoded = residence(encoder.value(), MediaPayloadKind::Packet);
    if (!encoded) return Bytes::failure(encoded.error());

    const auto decode = MediaVideoDecodeBuffer::allocationGeometry();
    const auto rawPacket = FFmpegBufferFactory::packetAllocationGeometry();
    const auto sw = FFmpegBufferFactory::frameAllocationGeometry(false);
    const auto hw = FFmpegBufferFactory::frameAllocationGeometry(true);
    const auto canonical = probeMediaMakeSharedAllocationGeometry<const MediaCanonicalLineage>();
    const auto identity = arrayControl<char>();
    const auto contribution = arrayControl<MediaCanonicalVideoContribution>();
    const auto frameOwner = probeMediaSeparateSharedControlGeometry<MediaCanonicalVideoFrameBuffer>();
    const auto packetOwner = probeMediaSharedAllocationGeometry<MediaCanonicalAccessUnitBuffer>(
        std::type_identity<MediaCanonicalAccessUnitBuffer::AllocationAllocator>{});
    const auto queue = MediaStandardContainerGeometry::deque<MediaVideoFrameRateState::TaggedFrame>(
        grid.maximumPendingFrames, true);
    if (!decode) return Bytes::failure(decode.error());
    if (!queue) return Bytes::failure(queue.error());
    for (const auto* cost : {&rawPacket, &sw, &hw, &canonical, &identity, &contribution, &frameOwner, &packetOwner})
        if (!*cost) return Bytes::failure(cost->error());

    const auto rawFrame = (std::max)(sw.value().bytes, hw.value().bytes);
    auto total = Bytes::success(queue.value().peakBytes);
    const auto charge = [&](std::uint64_t count, std::initializer_list<std::uint64_t> units) {
        for (auto bytes : units) {
            if (!total) return;
            auto cost = MediaCheckedArithmetic::multiply(count, bytes, "video grid retained metadata");
            total = cost ? MediaCheckedArithmetic::add(total.value(), cost.value(), "video grid total storage") : cost;
        }
    };
    const auto au = decode.value().accessUnit.bytes;
    const auto display = decode.value().display.bytes;
    const auto wrapper = decode.value().wrapper.bytes;
    const auto intervals = [&](std::uint64_t count) {
        charge(count, {canonical.value().bytes, grid.outputIdentity.size(), identity.value().bytes,
            sizeof(MediaCanonicalVideoContribution), contribution.value().bytes});
    };

    // The binder, decoder and rate converter can each be constructing one
    // result before publication. Each wrapper shares its underlying pixels.
    for (auto count : {packets.value().maximumRetainedObjects, std::uint64_t{1}})
        charge(count, {au, wrapper, rawPacket.value().bytes});
    // The grid replaces display wrappers with canonical intervals. Retain
    // upstream and parallel HDMI holders, not the downstream network slots.
    for (const auto& owner : pictures.value().contributions) {
        if (std::any_of(owner.retainingNodes.begin(), owner.retainingNodes.end(),
                [&](auto id) { return !reaches(frames.value(), id); }))
            charge(owner.maximumReferences, {au, display, wrapper, rawFrame});
    }
    charge(1, {au, display, wrapper, rawFrame}); // decoder construction
    charge(2, {au, display, wrapper, rawFrame}); // current and previous inputs
    for (auto count : {frames.value().maximumRetainedObjects, std::uint64_t{1}}) {
        intervals(count);
        charge(count, {rawFrame, sizeof(MediaCanonicalVideoFrameBuffer), frameOwner.value().bytes});
    }
    for (auto count : {encoded.value().maximumRetainedObjects, std::uint64_t{1}}) {
        intervals(count);
        charge(count, {packetOwner.value().bytes, rawPacket.value().bytes});
    }
    for (const auto& registry : registries) {
        if (!reaches(pictures.value(), registry.node)) continue;
        // Pending submission and resolved output may outlive registry entries.
        for (auto count : {static_cast<std::uint64_t>(registry.capacity), std::uint64_t{2}}) {
            if (registry.node == decoder.value()) charge(count, {au});
            else if (reaches(frames.value(), registry.node)) intervals(count);
            else charge(count, {au, display});
        }
    }
    return total;
} catch (const std::bad_alloc&) {
    return Bytes::failure(::media::ErrorInfo::allocationFailed("Display grid storage planning"));
}
} // namespace media::ffmpeg::graph
