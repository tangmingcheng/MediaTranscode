#include "internal/graph/planner/realtime/MediaDatagramTransportPlan.h"

#include "internal/graph/model/MediaNumericIpAddress.h"
#include "internal/graph/planner/realtime/MediaDatagramPacingRatePlanner.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include "internal/graph/planner/realtime/MediaRealtimeNetworkResourceLedgerPlanner.h"
#include "internal/graph/nodes/output/MediaRtpWireCommitState.h"

#include <algorithm>
#include <limits>
#include <new>
#include <sstream>
#include <unordered_set>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

constexpr std::uint64_t Ipv4HeaderBytes = 20;
constexpr std::uint64_t Ipv6HeaderBytes = 40;
constexpr std::uint64_t UdpHeaderBytes = 8;
::media::Result<std::uint64_t> bytesForResidence(
    std::uint64_t bytesPerSecond, MediaRunningTime residence)
{
    return MediaCheckedArithmetic::bytesForResidence(
        bytesPerSecond, residence.nanoseconds(),
        "Datagram residence byte demand");
}

std::uint64_t ceilDivide(
    std::uint64_t value, std::uint64_t divisor) noexcept
{
    return value / divisor + (value % divisor != 0 ? 1U : 0U);
}

} // namespace

MediaDatagramTransportPlanTemplate::MediaDatagramTransportPlanTemplate(
    MediaDatagramTransportPlanTemplateEncoding encoding) noexcept
    : m_encoding(std::move(encoding))
{
}

::media::Result<MediaDatagramTransportPlanTemplate>
MediaDatagramTransportPlanTemplate::create(
    std::string sessionKey,
    const MediaRealtimeDeploymentEnvelope& deployment,
    std::vector<MediaDatagramRemoteEndpointFact> remoteEndpoints,
    MediaWireTrafficEnvelope wireTraffic)
{
    using Result = ::media::Result<MediaDatagramTransportPlanTemplate>;
    const auto& facts = deployment.encode();
    auto pacingRate =
        MediaDatagramPacingRatePlanner::requiredWireBytesPerSecond(
            wireTraffic, facts.latency.maximumResidence);
    auto serviceWithinDeadline = bytesForResidence(
        pacingRate ? pacingRate.value() : 0,
        facts.latency.maximumResidence);
    if (sessionKey.empty() || remoteEndpoints.empty() ||
        wireTraffic.sustainedWireBytesPerSecond == 0 ||
        wireTraffic.peakWireBytesPerSecond <
            wireTraffic.sustainedWireBytesPerSecond ||
        wireTraffic.peakDatagramsPerSecond == 0 ||
        wireTraffic.burstWireBytes == 0 ||
        wireTraffic.burstDatagrams == 0 ||
        wireTraffic.maximumAtomicWireBytes == 0 ||
        wireTraffic.maximumAtomicDatagrams == 0 ||
        wireTraffic.maximumUdpPayloadBytes == 0 ||
        wireTraffic.maximumWireDatagramBytes == 0 ||
        wireTraffic.authority.empty()) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Datagram transport template requires complete positive wire demand and endpoints"));
    }
    if (!pacingRate) {
        return Result::failure(pacingRate.error());
    }
    if (!serviceWithinDeadline) {
        return Result::failure(serviceWithinDeadline.error());
    }
    if (facts.service.provisionedCapacityWireBytesPerSecond <
        wireTraffic.sustainedWireBytesPerSecond) {
        std::ostringstream out;
        out << "Datagram sustained wire demand exceeds managed service: demand="
            << wireTraffic.sustainedWireBytesPerSecond
            << " service="
            << facts.service.provisionedCapacityWireBytesPerSecond;
        return Result::failure(
            ::media::ErrorInfo::invalidArgument(out.str()));
    }
    if (pacingRate.value() >
        facts.service.provisionedCapacityWireBytesPerSecond) {
        std::ostringstream out;
        out << "Datagram final wire pacing demand exceeds its provisioned service capacity: required_rate="
            << pacingRate.value()
            << " provisioned_capacity="
            << facts.service.provisionedCapacityWireBytesPerSecond;
        return Result::failure(
            ::media::ErrorInfo::invalidArgument(out.str()));
    }
    if (serviceWithinDeadline.value() < wireTraffic.burstWireBytes) {
        std::ostringstream out;
        out << "Datagram wire burst exceeds service capacity within maximum residence: demand="
            << wireTraffic.burstWireBytes
            << " service_capacity=" << serviceWithinDeadline.value();
        return Result::failure(
            ::media::ErrorInfo::invalidArgument(out.str()));
    }
    if (remoteEndpoints.size() > facts.localPorts.portCount) {
        std::ostringstream out;
        out << "Datagram endpoint count exceeds reserved local ports: endpoints="
            << remoteEndpoints.size()
            << " ports=" << facts.localPorts.portCount;
        return Result::failure(
            ::media::ErrorInfo::invalidArgument(out.str()));
    }
    auto topology = mediaDatagramProtocolTopology(facts.resources.protocolLayout);
    if (!topology) return Result::failure(topology.error());
    if (remoteEndpoints.size() != topology.value().endpointRoles.size()) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Transport endpoints do not match the planned protocol topology"));
    }
    try {
        std::unordered_set<std::uint64_t> endpointIds;
        std::unordered_set<std::uint8_t> endpointRoles;
        endpointIds.reserve(remoteEndpoints.size());
        endpointRoles.reserve(remoteEndpoints.size());
        for (const auto& endpoint : remoteEndpoints) {
            const auto roles = topology.value().endpointRoles;
            if (std::find(roles.begin(), roles.end(), endpoint.role) == roles.end()) {
                return Result::failure(::media::ErrorInfo::invalidArgument(
                    "Transport endpoint role is outside the planned protocol topology"));
            }
            if (endpoint.endpointId == 0 || endpoint.port == 0 ||
                endpoint.role == MediaDatagramProtocolEndpointRole::Unknown ||
                endpoint.addressFamily != facts.localPorts.addressFamily ||
                !MediaNumericIpAddress::create(
                    endpoint.addressFamily, endpoint.numericAddress) ||
                !endpointIds.insert(endpoint.endpointId).second ||
                !endpointRoles.insert(
                    static_cast<std::uint8_t>(endpoint.role)).second) {
                return Result::failure(::media::ErrorInfo::invalidArgument(
                    "Datagram transport template requires unique numeric endpoints matching the reserved local address family"));
            }
        }
        return Result::success(MediaDatagramTransportPlanTemplate(
            MediaDatagramTransportPlanTemplateEncoding{
                std::move(sessionKey), facts, std::move(remoteEndpoints),
                std::move(wireTraffic)}));
    } catch (const std::bad_alloc&) {
        return Result::failure(::media::ErrorInfo::allocationFailed(
            "Datagram transport template"));
    }
}

::media::Result<MediaDatagramTransportPlan>
MediaDatagramTransportPlanTemplate::activate(std::uint64_t generation) const
{
    using Result = ::media::Result<MediaDatagramTransportPlan>;
    if (generation == 0) {
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Datagram transport activation generation must be positive"));
    }
    try {
        const auto& deployment = m_encoding.deployment;
        auto pacingRate =
            MediaDatagramPacingRatePlanner::requiredWireBytesPerSecond(
                m_encoding.wireTraffic,
                deployment.latency.maximumResidence);
        if (!pacingRate) {
            return Result::failure(pacingRate.error());
        }
        if (pacingRate.value() >
            deployment.service.provisionedCapacityWireBytesPerSecond) {
            return Result::failure(::media::ErrorInfo::invalidArgument(
                "Datagram activated wire pacing demand exceeds its provisioned service capacity"));
        }
        auto resourceLedger =
            MediaRealtimeNetworkResourceLedgerPlanner::plan(
                deployment.latency, deployment.observation,
                m_encoding.wireTraffic,
                deployment.mtu, deployment.resources.protocolLayout,
                deployment.resources.rawRtpProducers, deployment.resources.mpegTsProducer);
        if (!resourceLedger) {
            return Result::failure(resourceLedger.error());
        }
        const auto& resources = resourceLedger.value();
        std::optional<MediaDatagramTransmitEvidencePlan> evidence;
        if (deployment.observation.evidencePolicy !=
            MediaRealtimeTransmitEvidencePolicy::Disabled) {
            evidence = MediaDatagramTransmitEvidencePlan{
                MediaDatagramTransmitEvidenceKind::TransmitTimestamp,
                deployment.observation.evidencePolicy ==
                        MediaRealtimeTransmitEvidencePolicy::Fail
                    ? MediaDatagramEvidenceCoverageGapPolicy::Fail
                    : MediaDatagramEvidenceCoverageGapPolicy::Report,
                deployment.observation.authority,
                1,
                deployment.observation.maximumRunDatagrams,
                resources.maximumCorrelationEntries,
                deployment.observation.maximumDrainResidence};
        }
        std::vector<MediaDatagramEndpointPlan> endpoints;
        std::vector<std::uint64_t> endpointCoverage;
        std::vector<MediaDatagramLocalEndpointPlan> localEndpoints;
        endpoints.reserve(m_encoding.remoteEndpoints.size());
        endpointCoverage.reserve(m_encoding.remoteEndpoints.size());
        localEndpoints.reserve(m_encoding.remoteEndpoints.size());
        for (std::size_t index = 0;
             index < m_encoding.remoteEndpoints.size(); ++index) {
            const auto& remote = m_encoding.remoteEndpoints[index];
            const auto localPort = deployment.localPorts.firstPort == 0
                ? 0U
                : static_cast<std::uint32_t>(
                      deployment.localPorts.firstPort) +
                      static_cast<std::uint32_t>(index);
            if (localPort > static_cast<std::uint32_t>(
                    (std::numeric_limits<std::uint16_t>::max)())) {
                return Result::failure(::media::ErrorInfo::invalidArgument(
                    "Datagram local port allocation exceeds uint16 range"));
            }
            endpointCoverage.push_back(remote.endpointId);
            endpoints.push_back(MediaDatagramEndpointPlan{
                remote.endpointId,
                remote.addressFamily,
                remote.numericAddress,
                remote.port,
                MediaDatagramMtuEvidence{
                    deployment.mtu.authority,
                    deployment.mtu.maximumIpPacketBytes,
                    deployment.mtu.addressFamily == MediaIpAddressFamily::Ipv4
                        ? Ipv4HeaderBytes : Ipv6HeaderBytes,
                    UdpHeaderBytes,
                    deployment.mtu.senderMaximumPayloadBytes},
                m_encoding.wireTraffic.maximumUdpPayloadBytes,
                resources.maximumEndpointPendingDatagrams,
                resources.maximumEndpointPendingBytes,
                deployment.latency.maximumResidence,
                resources.socketBufferPerEndpoint});
            localEndpoints.push_back(MediaDatagramLocalEndpointPlan{
                remote.endpointId,
                deployment.localPorts.addressFamily,
                deployment.localPorts.numericAddress,
                static_cast<std::uint16_t>(localPort)});
        }
        MediaDatagramShapingPlanEncoding shaping{
            m_encoding.sessionKey,
            generation,
            MediaDatagramServiceScopePlan{
                deployment.serviceScope.kind,
                deployment.serviceScope.scopeId,
                deployment.serviceScope.coverageAuthority,
                std::move(endpointCoverage)},
            std::move(endpoints),
            MediaDatagramServiceCurvePlan{
                pacingRate.value(),
                deployment.service.provisionedCapacityWireBytesPerSecond,
                m_encoding.wireTraffic.maximumWireDatagramBytes,
                m_encoding.wireTraffic.authority + "+" +
                    deployment.latency.authority + "+" +
                    deployment.service.authority +
                    "+prepared-demand-pacing+provisioned-peak-service-rate+itu-y1221-gbra+rfc1363-maximum-rate-leaky-bucket"},
            MediaDatagramBacklogPlan{
                resources.maximumBacklogDatagrams,
                resources.maximumBacklogBytes,
                deployment.latency.targetResidence,
                deployment.latency.maximumReleaseJitter,
                deployment.latency.maximumResidence,
                deployment.latency.residenceOrigin,
                resources.commitBeforeNextReservation},
            MediaDatagramBatchPlan{
                resources.maximumBatchDatagrams,
                resources.maximumBatchBytes},
            MediaDatagramNetworkMemoryPlan{
                deployment.resources.maximumNetworkMemoryBytes,
                resources.admittedNetworkBytes,
                resources.admittedSocketBytes},
            std::move(evidence)};
        auto decoded = MediaDatagramShapingPlan::decode(std::move(shaping));
        if (!decoded) return Result::failure(decoded.error());
        auto topology = mediaDatagramProtocolTopology(deployment.resources.protocolLayout);
        if (!topology) return Result::failure(topology.error());
        std::vector<MediaRtpProtocolStoragePlan> instances;
        instances.reserve(topology.value().rtpInstances.size());
        for (const auto& roles : topology.value().rtpInstances) {
            auto rtp = endpointId(roles.rtp);
            auto rtcp = endpointId(roles.rtcp);
            if (!rtp || !rtcp) return Result::failure(!rtp ? rtp.error() : rtcp.error());
            auto storage = MediaRtpWireProtocolState::reservationStorageGeometry(
                resources.maximumBacklogDatagrams);
            if (!storage) return Result::failure(storage.error());
            instances.push_back({rtp.value(), rtcp.value(),
                resources.maximumBacklogDatagrams, storage.value()});
        }
        return Result::success(MediaDatagramTransportPlan{
            std::move(decoded).value(),
            std::move(localEndpoints), std::move(instances), resources.commitStorage, resources.rawRtpStorage,
            deployment.transportTiming.encodedReservationLead});
    } catch (const std::bad_alloc&) {
        return Result::failure(::media::ErrorInfo::allocationFailed(
            "activated Datagram transport plan"));
    }
}

const std::string& MediaDatagramTransportPlanTemplate::sessionKey() const noexcept
{
    return m_encoding.sessionKey;
}

const std::string&
MediaDatagramTransportPlanTemplate::serviceScopeId() const noexcept
{
    return m_encoding.deployment.serviceScope.scopeId;
}

const std::vector<MediaDatagramRemoteEndpointFact>&
MediaDatagramTransportPlanTemplate::remoteEndpoints() const noexcept
{
    return m_encoding.remoteEndpoints;
}

::media::Result<std::uint64_t>
MediaDatagramTransportPlanTemplate::endpointId(
    MediaDatagramProtocolEndpointRole role) const noexcept
{
    return mediaDatagramEndpointId(m_encoding.remoteEndpoints, role);
}

::media::Result<std::uint64_t> mediaDatagramEndpointId(
    std::span<const MediaDatagramRemoteEndpointFact> endpoints,
    MediaDatagramProtocolEndpointRole role) noexcept
{
    if (role == MediaDatagramProtocolEndpointRole::Unknown) {
        return ::media::Result<std::uint64_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Datagram endpoint role must be explicit"));
    }
    for (const auto& endpoint : endpoints) {
        if (endpoint.role == role) {
            return ::media::Result<std::uint64_t>::success(
                endpoint.endpointId);
        }
    }
    return ::media::Result<std::uint64_t>::failure(
        ::media::ErrorInfo::notInitialized(
            "Datagram endpoint role is absent from the transport plan"));
}

} // namespace media::ffmpeg::graph
