#include "internal/graph/planner/realtime/MediaRealtimeVideoRuntimePlanner.h"

#include "internal/graph/planner/capability/MediaSelectedEncoderPacketLayoutResolver.h"
#include "internal/graph/planner/realtime/MediaRealtimeEdgePolicyPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeMediaCapacityPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeDatagramTransportPlanner.h"
#include "internal/graph/planner/realtime/MediaRtpOutputIdentityPlanner.h"
#include "internal/graph/planner/realtime/MediaRtcpReportingPolicyPlanner.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpTranscodePlanner.h"
#include "internal/graph/protocol/sdp/MediaRtpSdpDescription.h"
#include "internal/graph/protocol/rtp/MediaRtcpWireGeometry.h"

#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include <algorithm>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

namespace media::ffmpeg::graph {
namespace {

constexpr std::int64_t VideoStartupMaximumWaitNs = 10'000'000'000;
constexpr int VideoRtpPayloadType = 96;
constexpr int VideoRtpClockRate = 90'000;
constexpr std::uint64_t InitialVideoGeneration = 1;

::media::Result<MediaVideoOnlySeparateRtpOutputRuntimePlan>
planSeparateRtp(
    MediaRealtimeOutputPlanningDraft& output,
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimeDeploymentEnvelope& deployment,
    const MediaPreparedEncoderEmissionEnvelope& preparedEmission)
{
    if (!output.videoOutput.scheduledTransport ||
        !output.videoOutput.scheduledPacketization || output.sdp.path.empty()) {
        return ::media::Result<
            MediaVideoOnlySeparateRtpOutputRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly scheduled RTP requires complete transport, packetization, SDP, and planner timing facts"));
    }
    const std::string& identity = request.mediaId;
    const std::string cname = MediaRtpOutputIdentityPlanner::cname(identity);
    const auto& endpoint =
        output.videoOutput.scheduledTransport->remoteRtpEndpoint();
    auto sdpIdentity = MediaSdpSessionIdentity::create(
        identity, 0, 0, identity, endpoint.addressFamily(),
        endpoint.numericAddress(), cname);
    if (!sdpIdentity) {
        return ::media::Result<
            MediaVideoOnlySeparateRtpOutputRuntimePlan>::failure(
            sdpIdentity.error());
    }
    auto remoteAddress = MediaNumericIpAddress::create(
        endpoint.addressFamily(), endpoint.numericAddress());
    auto compoundWireBytes = MediaRtcpWireGeometry::compoundWireBytes(
        cname.size(), endpoint.addressFamily());
    auto rtcpPolicy = remoteAddress && compoundWireBytes
        ? MediaRtcpReportingPolicyPlanner::plan(
              deployment, remoteAddress.value(),
              preparedEmission.sustainedPayloadBytesPerSecond,
              preparedEmission.authority,
              compoundWireBytes.value())
        : ::media::Result<MediaRtcpReportingPolicy>::failure(
              !remoteAddress ? remoteAddress.error() : compoundWireBytes.error());
    if (!rtcpPolicy) {
        return ::media::Result<
            MediaVideoOnlySeparateRtpOutputRuntimePlan>::failure(
                rtcpPolicy.error());
    }
    MediaSeparateRtpSdpRuntimePlan sdp{
        output.sdp.path,
        identity,
        identity,
        endpoint.addressFamily(),
        endpoint.numericAddress(),
        cname,
        MediaRtpSdpSessionIdPolicy::SharedNtpEpoch,
        MediaRtpSdpSessionVersionPolicy::ActivePlaybackGeneration};
    MediaScheduledRtpOutputPlan video{
        MediaScheduledStream::Video,
        std::move(*output.videoOutput.scheduledTransport),
        *output.videoOutput.scheduledPacketization,
        MediaRtpOutputIdentityPlanner::stableFfmpegMuxSsrc(
            identity + ".output.video"),
        MediaRtpOutputIdentityPlanner::stableNumeric(
            identity + ".video.timestamp"),
        VideoRtpClockRate,
        cname,
        deployment.encode().transportTiming.senderTransportLead,
        std::move(rtcpPolicy).value()};
    return ::media::Result<
        MediaVideoOnlySeparateRtpOutputRuntimePlan>::success(
        MediaVideoOnlySeparateRtpOutputRuntimePlan{
            std::move(video),
            std::move(sdp)});
}

::media::Result<MediaProjectMpegTsRuntimeOutputPlan> planProjectMpegTs(
    MediaRealtimeRtpTranscodePlanningDraft& outer,
    MediaRealtimeOutputPlanningDraft& output,
    const MediaRealtimeRtpTranscodeRequest& request,
    MediaRational outputFrameRate,
    const MediaRealtimeVideoStartupPlan& startup,
    const MediaPreparedRealtimeEmissionSet& preparedEmission)
{
    auto layout = MediaSelectedEncoderPacketLayoutResolver::resolve(
        outer.videoPlan);
    if (!layout) {
        return ::media::Result<
            MediaProjectMpegTsRuntimeOutputPlan>::failure(
            layout.error());
    }
    if (output.muxedOutput.url.empty()) {
        return ::media::Result<
            MediaProjectMpegTsRuntimeOutputPlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly Project MPEG-TS requires a planned output URL"));
    }
    if (!outer.deployment || !output.muxedOutput.maximumDatagramBytes) {
        return ::media::Result<MediaProjectMpegTsRuntimeOutputPlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly MPEG-TS requires deployment MTU authority"));
    }
    std::uint16_t maximumPacketsPerDatagram = 0;
    if (outer.outputTransport == MediaOutputTransportKind::RtpAvp ||
        outer.outputTransport == MediaOutputTransportKind::UdpDatagrams) {
        auto packetCount = MediaTsMuxPlan::maximumPacketsPerDatagram(
            *output.muxedOutput.maximumDatagramBytes,
            outer.outputTransport);
        if (!packetCount) {
            return ::media::Result<
                MediaProjectMpegTsRuntimeOutputPlan>::failure(
                packetCount.error());
        }
        maximumPacketsPerDatagram = packetCount.value();
    } else if (outer.outputTransport !=
               MediaOutputTransportKind::UdpDatagrams) {
        return ::media::Result<
            MediaProjectMpegTsRuntimeOutputPlan>::failure(
            ::media::ErrorInfo::unsupported(
                "VideoOnly Project MPEG-TS transport is unsupported"));
    }
    if (!output.muxedOutput.transportDecodeLead ||
        !output.muxedOutput.startupEmissionPreroll ||
        !output.muxedOutput.timingPolicy) {
        return ::media::Result<MediaProjectMpegTsRuntimeOutputPlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly MPEG-TS output requires a planned transport decode lead"));
    }
    auto videoCadence = MediaRunningTime::checkedFromTicks(
        1, outputFrameRate.den, outputFrameRate.num);
    if (!videoCadence) {
        return ::media::Result<MediaProjectMpegTsRuntimeOutputPlan>::failure(
            videoCadence.error());
    }
    auto protocol = MediaProjectMpegTsOutputPlan::createVideoOnly(
        outer.videoPlan.outputCodecName, layout.value(),
        *output.muxedOutput.timingPolicy,
        *output.muxedOutput.transportDecodeLead,
        *output.muxedOutput.startupEmissionPreroll,
        outer.outputTransport, maximumPacketsPerDatagram);
    if (!protocol) {
        return ::media::Result<
            MediaProjectMpegTsRuntimeOutputPlan>::failure(protocol.error());
    }
    std::optional<std::variant<MediaMpegTsUdpOutputPlan,
                               MediaMpegTsRtpOutputPlan>> transport;
    if (outer.outputTransport == MediaOutputTransportKind::UdpDatagrams) {
        if (output.muxedOutput.rtpTransport ||
            !output.muxedOutput.sdpPath.empty()) {
            return ::media::Result<
                MediaProjectMpegTsRuntimeOutputPlan>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "VideoOnly MPEG-TS/UDP rejects RTP transport facts"));
        }
        transport.emplace(
            std::in_place_type<MediaMpegTsUdpOutputPlan>,
            MediaMpegTsUdpOutputPlan{
                output.muxedOutput.url,
                MediaOutputResourceKind::ByteSink,
                MediaMuxSessionKind::ProjectMpegTs});
    } else {
        if (!output.muxedOutput.rtpTransport ||
            !output.muxedOutput.maximumDatagramBytes ||
            output.muxedOutput.sdpPath.empty()) {
            return ::media::Result<
                MediaProjectMpegTsRuntimeOutputPlan>::failure(
                ::media::ErrorInfo::notInitialized(
                    "VideoOnly MPEG-TS/RTP requires complete RTP and SDP facts"));
        }
        const auto& endpoint = output.muxedOutput.rtpTransport->remoteRtpEndpoint();
        auto remoteAddress = MediaNumericIpAddress::create(
            endpoint.addressFamily(), endpoint.numericAddress());
        const auto cname = MediaRtpOutputIdentityPlanner::cname(request.mediaId);
        auto compoundWireBytes = MediaRtcpWireGeometry::compoundWireBytes(
            cname.size(), endpoint.addressFamily());
        const auto& prepared = preparedEmission.video;
        auto rtcpPolicy = remoteAddress && compoundWireBytes
            ? MediaRtcpReportingPolicyPlanner::plan(
                  *outer.deployment, remoteAddress.value(),
                  prepared.sustainedPayloadBytesPerSecond,
                  prepared.authority, compoundWireBytes.value())
            : ::media::Result<MediaRtcpReportingPolicy>::failure(
                  !remoteAddress ? remoteAddress.error() : compoundWireBytes.error());
        if (!rtcpPolicy) {
            return ::media::Result<
                MediaProjectMpegTsRuntimeOutputPlan>::failure(
                    rtcpPolicy.error());
        }
        auto rtp = MediaMpegTsRtpOutputPlan::create(
            std::move(*output.muxedOutput.rtpTransport),
            *output.muxedOutput.maximumDatagramBytes,
            output.muxedOutput.sdpPath,
            request.mediaId, std::move(rtcpPolicy).value());
        if (!rtp || rtp.value().tsPacketsPerPayload() !=
                        maximumPacketsPerDatagram) {
            return ::media::Result<
                MediaProjectMpegTsRuntimeOutputPlan>::failure(
                rtp ? ::media::ErrorInfo::invalidArgument(
                          "VideoOnly MPEG-TS/RTP batching differs from its mux product")
                    : rtp.error());
        }
        transport.emplace(
            std::in_place_type<MediaMpegTsRtpOutputPlan>,
            std::move(rtp).value());
    }
    auto emission = MediaTsDatagramEmissionPlan::create(
        protocol.value().muxPlan(), videoCadence.value(), std::nullopt,
        startup.byteCapacity,
        outer.deployment->encode().latency.targetResidence);
    if (!emission) {
        return ::media::Result<MediaProjectMpegTsRuntimeOutputPlan>::failure(
            emission.error());
    }
    auto series = MediaTsProtocolSeriesBoundsPlanner::plan(protocol.value().muxPlan(), preparedEmission);
    if (!series) return ::media::Result<MediaProjectMpegTsRuntimeOutputPlan>::failure(series.error());
    return ::media::Result<MediaProjectMpegTsRuntimeOutputPlan>::success(
        MediaProjectMpegTsRuntimeOutputPlan{
            std::move(protocol).value(),
            MediaMuxSessionKind::ProjectMpegTs,
            std::move(emission).value(),
            std::move(series).value(),
            outer.outputTransport == MediaOutputTransportKind::RtpAvp
                ? startup.byteCapacity
                : 0,
            std::move(*transport)});
}

::media::Result<MediaRealtimeVideoStartupPlan> planStartup(
    const MediaRealtimeGraphResourceLedgerPlan& ledger)
{
    auto capacity = MediaRealtimeMediaCapacityPlanner::plan(ledger);
    if (!capacity || capacity.value().audioUnits) {
        return ::media::Result<MediaRealtimeVideoStartupPlan>::failure(
            capacity ? ::media::ErrorInfo::invalidArgument(
                           "VideoOnly runtime rejects audio capacity")
                     : capacity.error());
    }
    return ::media::Result<MediaRealtimeVideoStartupPlan>::success(
        MediaRealtimeVideoStartupPlan{
            true,
            MediaRunningTime::fromNanoseconds(VideoStartupMaximumWaitNs),
            capacity.value().videoUnits,
            capacity.value().videoUnitBytes,
            capacity.value().videoBytes});
}

void applyStartupMemoryBounds(
    MediaEdgePolicy& policy,
    const MediaRealtimeVideoStartupPlan& startup) noexcept
{
    auto& memory = policy.bufferPolicy.memoryBudget;
    memory.maxBytes = startup.byteCapacity;
    memory.softLimitBytes = startup.byteCapacity;
    memory.reservedBytes = 0;
    memory.maxBuffers = startup.packetCapacity;
    memory.preallocatedBuffers = 0;
    memory.enforceHardLimit = true;
    memory.allowDynamicGrowth = false;
}

MediaVideoLineageEdgePolicySet planLineageEdges(
    const MediaRealtimeEdgePolicySet& policies,
    const MediaRealtimeVideoStartupPlan& startup)
{
    MediaVideoLineageEdgePolicySet lineage{
        policies.synchronizedPacket,
        policies.atomicVideoPacket,
        policies.synchronizedVideoFrame,
        policies.preparedVideoFrame};
    applyStartupMemoryBounds(lineage.ingressPacket, startup);
    applyStartupMemoryBounds(lineage.startupPacket, startup);
    return lineage;
}

} // namespace

::media::Result<MediaEdgePolicy> MediaRealtimeVideoRuntimePlanner::planSchedulerInput(
    MediaGraphQueueParameters queues, const MediaRealtimeVideoStartupPlan& startup,
    const MediaRealtimeVideoTimingPlan& timing, const MediaRealtimeVideoSchedulingPlan& schedule)
{
    using Result = ::media::Result<MediaEdgePolicy>;
    auto steady = schedule.transportLead.checkedAdd(schedule.protocolPreparationLead);
    if (!steady) return Result::failure(steady.error());
    auto hold = schedule.activationLead.checkedSubtract(steady.value());
    if (!hold) return Result::failure(hold.error());
    const auto rate = timing.outputFrameRate;
    if (hold.value().nanoseconds() < 0 || rate.num <= 0 || rate.den <= 0 ||
        !schedule.pacingEnabled || queues.packet != startup.packetCapacity)
        return Result::failure(::media::ErrorInfo::invalidArgument("Invalid video scheduler input window"));
    // Preflight replay can produce pictures without waiting a frame period.
    // Add its burst to steady residence and the initial release hold.
    auto bytes = startup.byteCapacity;
    if (timing.packetTimingMode == MediaRealtimeVideoPacketTimingMode::PlannedCadence &&
        (hold.value().nanoseconds() > 0 || schedule.replayPictures)) {
        using Math = MediaCheckedArithmetic;
        auto scale = Math::multiply(rate.den, 1'000'000'000ULL, "video scheduler cadence denominator");
        if (!scale) return Result::failure(scale.error());
        auto activation = Math::ceilScale(hold.value().nanoseconds(), rate.num, scale.value(), "activation pictures");
        if (!activation) return Result::failure(activation.error());
        auto extra = Math::add(activation.value(), schedule.replayPictures, "scheduler startup pictures");
        if (!extra) return Result::failure(extra.error());
        auto slots = Math::add(queues.packet, extra.value(), "video scheduler input slots");
        if (!slots) return Result::failure(slots.error());
        if (slots.value() > (std::numeric_limits<std::size_t>::max)())
            return Result::failure(::media::ErrorInfo::invalidArgument("Video scheduler input exceeds size_t"));
        auto payload = Math::multiply(extra.value(), startup.maximumUnitBytes, "scheduler startup picture bytes");
        if (!payload) return Result::failure(payload.error());
        auto total = Math::add(bytes, payload.value(), "video scheduler input bytes");
        if (!total) return Result::failure(total.error());
        queues.packet = static_cast<std::size_t>(slots.value());
        bytes = total.value();
    }
    auto policies = MediaRealtimeEdgePolicyPlanner::planWithSynchronizedPacketMemoryBudget(
        queues, bytes, queues.packet);
    if (!policies) return Result::failure(policies.error());
    return Result::success(std::move(policies).value().synchronizedPacket);
}

::media::Result<MediaRealtimeVideoRuntimePlan>
MediaRealtimeVideoRuntimePlanner::plan(
    MediaRealtimeRtpTranscodePlanningDraft& outer,
    MediaRealtimeOutputPlanningDraft output,
    const MediaRealtimeRtpTranscodeRequest& request,
    MediaRational sourceTimeBase,
    MediaRational outputFrameRate,
    const MediaPreparedRealtimeEmissionSet& preparedEmission,
    const std::optional<MediaRtspPublicationPlan>& publication, std::uint64_t replayPictures)
{
    if (!sourceTimeBase.isKnown() || sourceTimeBase.num <= 0 ||
        sourceTimeBase.den <= 0 || !outputFrameRate.isKnown() ||
        outputFrameRate.num <= 0 || outputFrameRate.den <= 0) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly runtime requires planner-selected source timing and output cadence"));
    }
    if (request.mediaId.empty()) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly runtime requires an explicit media identity"));
    }
    if (!outer.resourceLedger) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly runtime requires the graph resource ledger"));
    }
    auto startup = planStartup(*outer.resourceLedger);
    if (!startup) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            startup.error());
    }
    MediaRealtimeVideoPacketTimingMode packetTimingMode;
    MediaRational scheduledPacketTimeBase;
    if (outer.videoPlan.branchMode == MediaBranchMode::CopyPacket) {
        packetTimingMode =
            MediaRealtimeVideoPacketTimingMode::PacketDuration;
        scheduledPacketTimeBase = sourceTimeBase;
    } else if (outer.videoPlan.branchMode ==
               MediaBranchMode::TranscodeFrame) {
        packetTimingMode =
            MediaRealtimeVideoPacketTimingMode::PlannedCadence;
        scheduledPacketTimeBase = MediaRational{
            outputFrameRate.den, outputFrameRate.num};
    } else {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            ::media::ErrorInfo::unsupported(
                "VideoOnly runtime requires an enabled video pipeline"));
    }

    auto plannedEdges = MediaRealtimeEdgePolicyPlanner::
        planWithSynchronizedPacketMemoryBudget(
            outer.queues, startup.value().byteCapacity,
            startup.value().packetCapacity);
    if (!plannedEdges) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            plannedEdges.error());
    }
    MediaRealtimeEdgePolicySet edgePolicies =
        std::move(plannedEdges).value();
    MediaVideoLineageEdgePolicySet lineageEdgePolicies =
        planLineageEdges(edgePolicies, startup.value());

    if (request.output.transport == MediaOutputTransportKind::RtspPublish) {
        if (!publication || !publication->valid() || publication->url != request.output.url)
            return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
                ::media::ErrorInfo::invalidArgument("Missing or inconsistent RTSP publication plan"));
        const auto zero = MediaRunningTime::fromNanoseconds(0);
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::success({
            std::move(startup).value(),
            {sourceTimeBase, outputFrameRate, scheduledPacketTimeBase, packetTimingMode},
            {false, zero, zero, zero, zero, InitialVideoGeneration, 0, std::nullopt}, MediaProtocolOutputSessionKey(request.mediaId),
            output.packetCopyNormalizationRequired, *publication,
            std::nullopt, outer.queues, std::move(edgePolicies), std::move(lineageEdgePolicies), outer.threadingPolicy});
    }
    std::optional<MediaRealtimeVideoOutputAdapterPlan> adapter;
    std::optional<MediaRunningTime> activationOutputLead;
    std::optional<MediaRunningTime> transportLead;
    if (!outer.deployment) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly Datagram transport requires planner-owned deployment facts"));
    }
    const auto protocolPreparationLead =
        outer.deployment->encode().latency.targetResidence;
    if (protocolPreparationLead <= MediaRunningTime::fromNanoseconds(0)) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly protocol preparation requires the planned Datagram target residence"));
    }
    if (outer.outputLayout == RealtimeOutputStreamLayout::SeparateStreams) {
        auto planned = planSeparateRtp(
            output, request, *outer.deployment, preparedEmission.video);
        if (!planned) {
            return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
                planned.error());
        }
        auto activationLead = planned.value().video.senderLead.checkedAdd(
            protocolPreparationLead);
        if (!activationLead) {
            return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
                activationLead.error());
        }
        activationOutputLead = activationLead.value();
        transportLead = planned.value().video.senderLead;
        adapter.emplace(
            std::in_place_type<MediaVideoOnlySeparateRtpOutputRuntimePlan>,
            std::move(planned).value());
    } else if (outer.outputLayout ==
               RealtimeOutputStreamLayout::MuxedTransportStream) {
        auto planned = planProjectMpegTs(
            outer, output, request, outputFrameRate, startup.value(),
            preparedEmission);
        if (!planned) {
            return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
                planned.error());
        }
        const auto startupPreparationLead = (std::max)(
            planned.value().protocol.muxPlan().startupEmissionPreroll(),
            protocolPreparationLead);
        auto projectActivationLead =
            planned.value().protocol.muxPlan().transportDecodeLead().checkedAdd(
                startupPreparationLead);
        if (!projectActivationLead) {
            return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
                projectActivationLead.error());
        }
        activationOutputLead = projectActivationLead.value();
        transportLead =
            planned.value().protocol.muxPlan().transportDecodeLead();
        adapter.emplace(
            std::in_place_type<MediaProjectMpegTsRuntimeOutputPlan>,
            std::move(planned).value());
    } else {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            ::media::ErrorInfo::unsupported(
                "VideoOnly runtime output layout is unsupported"));
    }

    auto datagramTransport = std::visit(
        [&](const auto& plannedOutput) {
            if constexpr (std::is_same_v<std::decay_t<decltype(plannedOutput)>, MediaRtspPublicationPlan>) {
                return ::media::Result<MediaDatagramTransportPlanTemplate>::failure(
                    ::media::ErrorInfo::invalidArgument("RTSP publication cannot own a datagram transport plan"));
            } else {
                return MediaRealtimeDatagramTransportPlanner::plan(
                    request.mediaId, *outer.deployment, plannedOutput, preparedEmission);
            }
        },
        *adapter);
    if (!datagramTransport) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            datagramTransport.error());
    }
    // Limit timestamp smoothing to the nominal media span of the planned
    // packet queue. Admission and actual bytes remain independently bounded.
    if (outer.queues.packet == 0 || outer.queues.packet >
            static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)())) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            ::media::ErrorInfo::invalidArgument("Video cadence lookahead requires bounded packet slots"));
    }
    auto lookahead = MediaRunningTime::checkedFromTicks(
        static_cast<std::int64_t>(outer.queues.packet), outputFrameRate.den, outputFrameRate.num);
    if (!lookahead || lookahead.value().nanoseconds() <= 0) {
        return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(
            lookahead ? ::media::ErrorInfo::invalidArgument("Video cadence lookahead is below clock resolution")
                      : lookahead.error());
    }
    const MediaRealtimeVideoTimingPlan timing{sourceTimeBase, outputFrameRate, scheduledPacketTimeBase, packetTimingMode};
    MediaRealtimeVideoSchedulingPlan schedule{true, lookahead.value(), *activationOutputLead, *transportLead,
        protocolPreparationLead, InitialVideoGeneration, replayPictures, std::nullopt};
    auto input = planSchedulerInput(outer.queues, startup.value(), timing, schedule);
    if (!input) return ::media::Result<MediaRealtimeVideoRuntimePlan>::failure(input.error());
    schedule.inputPolicy = std::move(input).value();
    return ::media::Result<MediaRealtimeVideoRuntimePlan>::success(
        MediaRealtimeVideoRuntimePlan{
            std::move(startup).value(), timing, std::move(schedule),
            MediaProtocolOutputSessionKey(request.mediaId),
            output.packetCopyNormalizationRequired,
            std::move(*adapter),
            std::move(datagramTransport).value(),
            outer.queues,
            std::move(edgePolicies),
            std::move(lineageEdgePolicies),
            outer.threadingPolicy});
}

} // namespace media::ffmpeg::graph
