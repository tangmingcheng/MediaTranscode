#include "internal/graph/runtime/validation/MediaAvSyncGraphShapeValidator.h"

#include "internal/graph/planner/avsync/MediaAvSyncPlanValidator.h"
#include "internal/graph/runtime/validation/MediaAvCommonCoreShapeValidator.h"
#include "internal/graph/runtime/validation/MediaAvRuntimeRegistrationValidator.h"
#include "internal/graph/runtime/validation/MediaOutputAuthorityShapeValidator.h"
#include "internal/graph/runtime/validation/MediaSourceClockShapeValidator.h"
#include "internal/graph/planner/realtime/MediaAvContinuousAggregatePlan.h"
#include "internal/graph/runtime/validation/MediaAvSyncGraphShape.h"
#include "internal/graph/runtime/validation/MediaGraphShapeQuery.h"

#include <algorithm>
#include <unordered_set>
#include <unordered_map>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

bool isSynchronizedNode(MediaNodeKind kind) noexcept
{
    switch (kind) {
    case MediaNodeKind::ContinuousAudioAggregate:
    case MediaNodeKind::AvContinuousAggregate:
    case MediaNodeKind::SourceClockStateFanout:
    case MediaNodeKind::LockedPacketGate:
    case MediaNodeKind::CanonicalInput:
    case MediaNodeKind::AvStartupCoordinator:
    case MediaNodeKind::AvStartupClock:
    case MediaNodeKind::PlaybackEpochBinder:
    case MediaNodeKind::ActivatedStartupReleaseSequencer:
    case MediaNodeKind::AvBoundReleaseExtractor:
    case MediaNodeKind::AudioDriftController:
    case MediaNodeKind::AvOutputScheduler:
    case MediaNodeKind::ScheduledOutputRouter:
    case MediaNodeKind::RtpControlOutput:
    case MediaNodeKind::RtpClockGroup:
    case MediaNodeKind::RtpClockSnapshotFanout:
    case MediaNodeKind::RtpSourceClockStateAdapter:
    case MediaNodeKind::RtpPacketClockBinder:
    case MediaNodeKind::DemuxPacketClockBinder:
        return true;
    default:
        return false;
    }
}

} // namespace

::media::Status MediaAvSyncGraphShapeValidator::validate(
    const MediaGraph& graph,
    const MediaAvSyncRuntimeBinding& binding)
{
    const auto invalid = [](const char* message) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(message));
    };
    if (binding.domains.empty() || !binding.outputGroupKey.valid())
        return invalid("Synchronized graph requires typed domains and its explicit output group");
    if (std::holds_alternative<MediaScheduledRtspPublicationPlan>(binding.outputProduct)) {
        if (binding.datagramTransport) return invalid("RTSP graph contains a datagram transport");
    } else {
        if (!binding.datagramTransport) return invalid("Missing scheduled datagram transport");
        if (auto status = binding.scheduling.validate(binding.outputProduct,
                binding.datagramTransport->encode().deployment.latency.targetResidence); !status) return status;
    }
    auto activation = binding.scheduling.activationLead(binding.outputProduct);
    if (!activation) return ::media::Status::failure(activation.error());
    const auto activationLead = std::to_string(activation.value().nanoseconds());
    std::size_t schedulerCount = 0;
    for (const auto& node : graph.nodes()) {
        if (node.kind == MediaNodeKind::AvStartupCoordinator &&
            node.options.value("av_startup.sync_group") == binding.outputGroupKey.value() &&
            node.options.value("av_startup.output_lead_ns") != activationLead)
            return invalid("A/V coordinator differs from its encoded output scheduling contract");
        if (node.kind == MediaNodeKind::ActivatedStartupReleaseSequencer &&
            node.options.value("activated_startup_release_sequencer.sync_group") ==
                binding.outputGroupKey.value() &&
            node.options.value("activated_startup_release_sequencer.output_lead_ns") != activationLead)
            return invalid("A/V activation differs from its encoded output scheduling contract");
        if (node.kind != MediaNodeKind::AvOutputScheduler) continue;
        ++schedulerCount;
        if (node.options.value("av_scheduler.sync_group") != binding.outputGroupKey.value() ||
            node.options.value("av_scheduler.submission") != "encoded_access_unit" ||
            node.options.value("av_scheduler.transport_lead_ns") !=
                std::to_string(binding.scheduling.transportLead.nanoseconds()) ||
            node.options.value("av_scheduler.protocol_preparation_lead_ns") !=
                std::to_string(binding.scheduling.protocolPreparationLead.nanoseconds()))
            return invalid("A/V encoded scheduler differs from its typed output contract");
    }
    if (schedulerCount != 1)
        return invalid("A/V output requires exactly one encoded scheduler");
    std::unordered_set<std::string> groups;
    std::unordered_map<std::uint64_t, std::size_t> owners;
    std::vector<std::vector<MediaNodeId>> members(binding.domains.size());
    const MediaAvOutputDomainBinding* continuousOutput = nullptr;
    std::size_t outputCount = 0;
    std::size_t sourceCount = 0;
    std::unordered_set<const MediaPreparedVideoDecoder*> preparedDecoders;
    for (std::size_t index = 0; index < binding.domains.size(); ++index) {
        const auto& domain = binding.domains[index];
        if (!domain.groupKey.valid() || !groups.insert(domain.groupKey.value()).second)
            return invalid("A/V domains require unique valid group identities");
        if (auto plan = MediaAvSyncPlanValidator::validateDomain(domain.plan, domain.domainRole()); !plan) return plan;
        if (const auto* shared = std::get_if<MediaAvSharedSourceOutputDomainBinding>(&domain.role)) {
            if (binding.domains.size() != 1)
                return invalid("Shared source/output registration is a complete single domain contract");
            shared->registration.processing.forEach([&](MediaNodeId id) { members[index].push_back(id); });
            ++outputCount;
        } else if (const auto* source = std::get_if<MediaAvSourceDomainBinding>(&domain.role)) {
            if (!source->preparedVideoDecoder ||
                !preparedDecoders.insert(source->preparedVideoDecoder.get()).second)
                return invalid("Source domains require distinct prepared decoder ownership");
            members[index] = source->registration.processingMembers;
            ++sourceCount;
        } else {
            continuousOutput = &std::get<MediaAvOutputDomainBinding>(domain.role);
            members[index] = continuousOutput->registration.processingMembers;
            ++outputCount;
        }
        const bool producesOutput = !std::holds_alternative<MediaAvSourceDomainBinding>(domain.role);
        if (producesOutput != (domain.groupKey == binding.outputGroupKey))
            return invalid("A/V output group must identify its unique declared output domain");
        if (members[index].empty()) return invalid("A/V domain cannot own an empty processing partition");
        for (const auto member : members[index]) {
            if (!member.isValid() || !graph.findNode(member) || !owners.emplace(member.value, index).second)
                return invalid("A/V domain ownership must be valid, disjoint and duplicate-free");
        }
    }
    if (outputCount != 1 || owners.size() != graph.nodes().size())
        return invalid("A/V domains must cover the complete graph with one output authority");
    if (continuousOutput) {
        if (!sourceCount || !continuousOutput->aggregatePlan ||
            binding.audioExecutionProduct != MediaSynchronizedAudioExecutionProduct::FrameTranscode)
            return invalid("Continuous aggregation requires source domains and planned audio transcode");
        const auto& aggregate = *continuousOutput->aggregatePlan;
        if (aggregate.outputGroupKey != binding.outputGroupKey || aggregate.sources.size() != sourceCount ||
            aggregate.audioSource >= sourceCount || !continuousOutput->preparedVideoEncoder ||
            !continuousOutput->preparedCanvas)
            return invalid("Aggregate source and output identities disagree with runtime domains");
        std::unordered_set<std::string> aggregateGroups;
        for (const auto& input : aggregate.sources) {
            bool found = false;
            for (const auto& domain : binding.domains) {
                if (domain.groupKey == input.groupKey && std::holds_alternative<MediaAvSourceDomainBinding>(domain.role)) found = true;
            }
            if (!found || !aggregateGroups.insert(input.groupKey.value()).second)
                return invalid("Aggregate inputs must name each registered source domain exactly once");
        }
    }
    for (std::size_t index = 0; index < binding.domains.size(); ++index) {
        const auto& domain = binding.domains[index];
        const MediaAvDomainValidationView view{domain.groupKey, domain.plan, domain.role,
            domain.edgePolicies, binding.datagramTransport, binding.audioExecutionProduct,
            binding.outputProduct, members[index]};
        if (!std::holds_alternative<MediaAvOutputDomainBinding>(domain.role)) {
            if (auto source = MediaSourceClockShapeValidator::validate(graph, view); !source) return source;
        }
        if (auto common = MediaAvCommonCoreShapeValidator::validate(graph, view); !common) return common;
        if (auto registration = MediaAvRuntimeRegistrationValidator::validate(graph, view); !registration) return registration;
        if (domain.groupKey == binding.outputGroupKey) {
            if (auto output = MediaOutputAuthorityShapeValidator::validate(graph, view); !output) return output;
        }
    }
    if (continuousOutput) {
        const auto& aggregate = *continuousOutput->aggregatePlan;
        if (aggregate.preparationLead != activation.value())
            return invalid("Aggregate activation differs from its encoded output scheduling contract");
        const auto* scheduler = graph.findNode(continuousOutput->registration.outputScheduler);
        if (!scheduler || scheduler->outputPorts.size() != 2 ||
            !scheduler->findOutputPort("scheduled") ||
            !MediaGraphShapeQuery::validPort(scheduler->findOutputPort("activation"),
                MediaPortDirection::Output, MediaStreamKind::Metadata, MediaEdgeKind::Event,
                MediaPayloadKind::GraphEvent) ||
            scheduler->options.value("av_scheduler.activation_lead_ns") !=
                std::to_string(activation.value().nanoseconds()))
            return invalid("Continuous scheduler activation differs from its planned ports or lead");
        const auto aggregateId = continuousOutput->registration.activationOwner;
        const auto* aggregateNode = graph.findNode(aggregateId);
        const auto audioId = continuousOutput->registration.audioAggregate;
        const auto* audioNode = graph.findNode(audioId);
        if (!audioNode) return invalid("Continuous output lacks its audio owner");
        const auto audioIncoming = [&](const char* name) -> const MediaEdge* {
            const auto* port = audioNode->findInputPort(name);
            return port ? MediaGraphShapeQuery::singleIncomingEdge(graph, port->id) : nullptr;
        };
        const auto incoming = [&](const char* name) -> const MediaEdge* {
            const auto* port = aggregateNode->findInputPort(name);
            return port ? MediaGraphShapeQuery::singleIncomingEdge(graph, port->id) : nullptr;
        };
        const auto discardedAudioCount = std::count_if(aggregate.sources.begin(), aggregate.sources.end(),
            [](const auto& source) { return source.discardedAudioPort.has_value(); });
        if (aggregateNode->inputPorts.size() != 2u * aggregate.sources.size() + 1u + discardedAudioCount ||
            aggregateNode->outputPorts.size() != 2u || audioNode->inputPorts.size() != 3u || audioNode->outputPorts.size() != 1u ||
            !MediaGraphShapeQuery::validPort(aggregateNode->findOutputPort("video"),
                MediaPortDirection::Output, MediaStreamKind::Video, MediaEdgeKind::RawFrame, MediaPayloadKind::Frame) ||
            !MediaGraphShapeQuery::validPort(audioNode->findOutputPort("audio"),
                MediaPortDirection::Output, MediaStreamKind::Audio, MediaEdgeKind::SoftwareFrame, MediaPayloadKind::Frame) ||
            !MediaGraphShapeQuery::validPort(aggregateNode->findOutputPort("activated"),
                MediaPortDirection::Output, MediaStreamKind::Metadata, MediaEdgeKind::Event, MediaPayloadKind::GraphEvent))
            return invalid("Aggregate ports must match its source frames, epochs, audio and codec contracts");
        for (const auto& codec : {std::pair{"video_codec", MediaNodeKind::CodecResolver},
                                  std::pair{"audio_codec", MediaNodeKind::AudioCodecResolver}}) {
            const auto* edge = codec.second == MediaNodeKind::AudioCodecResolver ? audioIncoming(codec.first) : incoming(codec.first);
            if (!edge || !graph.findNode(edge->from.nodeId) || !graph.findPort(edge->from.portId) ||
                !owners.contains(edge->from.nodeId.value) ||
                graph.findNode(edge->from.nodeId)->kind != codec.second ||
                graph.findPort(edge->from.portId)->name != "encoder" ||
                binding.domains[owners.at(edge->from.nodeId.value)].groupKey != binding.outputGroupKey)
                return invalid("Aggregate codec preparation must come from its output domain resolver");
        }
        for (std::size_t index = 0; index < aggregate.sources.size(); ++index) {
            const auto& inputPlan = aggregate.sources[index];
            const MediaAvSourceDomainBinding* source = nullptr;
            for (const auto& domain : binding.domains) {
                if (domain.groupKey == inputPlan.groupKey) {
                    source = std::get_if<MediaAvSourceDomainBinding>(&domain.role);
                    const bool hasAudio = domain.plan.members == MediaTranscodeStreamSet::AudioVideo;
                    if (inputPlan.audioIdentity.has_value() != hasAudio ||
                        inputPlan.audioIdentity != domain.plan.startup.audioIdentity ||
                        domain.plan.startup.videoIdentity != inputPlan.videoIdentity ||
                        (index == aggregate.audioSource && !hasAudio) ||
                        inputPlan.discardedAudioPort.has_value() != (hasAudio && index != aggregate.audioSource))
                        return invalid("Aggregate input identities and ports differ from source domain members");
                }
            }
            const auto* video = incoming(inputPlan.videoPort.c_str());
            const auto epochPort = "source_epoch_" + std::to_string(index);
            const auto* epoch = incoming(epochPort.c_str());
            if (!source || !video || !epoch || !graph.findPort(video->from.portId) ||
                !graph.findPort(epoch->from.portId) ||
                video->from.nodeId != source->registration.preparationOwner ||
                graph.findPort(video->from.portId)->name != "frame" ||
                epoch->from.nodeId != source->registration.input.activationSequencer ||
                graph.findPort(epoch->from.portId)->name != "activated")
                return invalid("Aggregate inputs must bind each source preparation frame and activation event exactly");
            if (inputPlan.discardedAudioPort) {
                const auto* discarded = incoming(inputPlan.discardedAudioPort->c_str());
                if (index == aggregate.audioSource || inputPlan.discardedAudioPort->empty() ||
                    !discarded || !graph.findNode(discarded->from.nodeId) ||
                    !graph.findPort(discarded->from.portId) || !owners.contains(discarded->from.nodeId.value) ||
                    graph.findNode(discarded->from.nodeId)->kind != MediaNodeKind::AudioResample ||
                    graph.findPort(discarded->from.portId)->name != "frame" ||
                    binding.domains[owners.at(discarded->from.nodeId.value)].groupKey != inputPlan.groupKey)
                    return invalid("Discarded audio must bind its nonselected source resampler exactly");
            }
        }
        const auto* audio = audioIncoming(aggregate.audioPort.c_str());
        if (!audio || !graph.findNode(audio->from.nodeId) || !graph.findPort(audio->from.portId) ||
            !owners.contains(audio->from.nodeId.value) || graph.findNode(audio->from.nodeId)->kind != MediaNodeKind::AudioResample ||
            graph.findPort(audio->from.portId)->name != "frame" ||
            binding.domains[owners.at(audio->from.nodeId.value)].groupKey != aggregate.sources[aggregate.audioSource].groupKey)
            return invalid("Aggregate audio must bind the planned source resampler");
        const auto* audioActivation = audioIncoming("activated");
        if (!audioActivation || audioActivation->from.nodeId != aggregateId ||
            !graph.findPort(audioActivation->from.portId) ||
            graph.findPort(audioActivation->from.portId)->name != "activated")
            return invalid("Audio aggregate activation must come from the unique output authority");
        for (const auto& edge : graph.edges()) {
            if (!owners.contains(edge.from.nodeId.value) || !owners.contains(edge.to.nodeId.value))
                return invalid("A/V edge refers to an unowned node");
            const auto fromOwner = owners.at(edge.from.nodeId.value);
            const auto toOwner = owners.at(edge.to.nodeId.value);
            const auto* from = graph.findNode(edge.from.nodeId);
            const auto* to = graph.findNode(edge.to.nodeId);
            const auto* fromPort = graph.findPort(edge.from.portId);
            const auto* toPort = graph.findPort(edge.to.portId);
            if (!from || !to || !fromPort || !toPort)
                return invalid("A/V domain edge has invalid endpoints");
            if (to->kind == MediaNodeKind::VideoEncode || to->kind == MediaNodeKind::AudioEncode) {
                if (toPort->name == "frame" &&
                    (from->id != (to->kind == MediaNodeKind::VideoEncode ? aggregateId : audioId) || fromPort->name != (to->kind == MediaNodeKind::VideoEncode ? "video" : "audio")))
                    return invalid("Continuous encoder frames must come from the unique aggregate boundary");
            }
            if (fromOwner == toOwner) continue;
            const bool fromOutput = binding.domains[fromOwner].groupKey == binding.outputGroupKey;
            const bool toOutput = binding.domains[toOwner].groupKey == binding.outputGroupKey;
            if (fromOutput == toOutput)
                return invalid("A/V source domains cannot exchange processing payloads directly");
            bool allowed = false;
            if (to->id == aggregateId) {
                for (std::size_t index = 0; index < aggregate.sources.size(); ++index) {
                    if (binding.domains[fromOwner].groupKey != aggregate.sources[index].groupKey) continue;
                    const auto& source = std::get<MediaAvSourceDomainBinding>(binding.domains[fromOwner].role);
                    allowed = (toPort->name == aggregate.sources[index].videoPort &&
                        from->id == source.registration.preparationOwner && fromPort->name == "frame") ||
                        (toPort->name == "source_epoch_" + std::to_string(index) &&
                         from->id == source.registration.input.activationSequencer && fromPort->name == "activated") ||
                        (aggregate.sources[index].discardedAudioPort &&
                         toPort->name == *aggregate.sources[index].discardedAudioPort &&
                         from->kind == MediaNodeKind::AudioResample && fromPort->name == "frame");
                }
            } else if (to->id == audioId) {
                allowed = binding.domains[fromOwner].groupKey == aggregate.sources[aggregate.audioSource].groupKey &&
                    toPort->name == aggregate.audioPort && from->kind == MediaNodeKind::AudioResample && fromPort->name == "frame";
            } else if (fromOutput && fromPort->name == "encoder" && toPort->name == "codec") {
                allowed = (from->kind == MediaNodeKind::CodecResolver && to->kind == MediaNodeKind::VideoFilter) ||
                    (from->kind == MediaNodeKind::AudioCodecResolver && to->kind == MediaNodeKind::AudioResample);
            }
            if (!allowed) return invalid("A/V cross-domain edge bypasses its planned aggregation or codec preparation boundary");
        }
    }
    const MediaAvSyncGraphShape complete(graph);
    if (auto aggregateCount = complete.requireExact({
            {MediaNodeKind::AvContinuousAggregate, continuousOutput ? 1u : 0u, "continuous video aggregate"},
            {MediaNodeKind::ContinuousAudioAggregate, continuousOutput ? 1u : 0u, "continuous audio aggregate"}},
            "A/V domain shape"); !aggregateCount) return aggregateCount;
    return ::media::Status::success();
}

::media::Status MediaAvSyncGraphShapeValidator::validateAbsent(
    const MediaGraph& graph)
{
    for (const MediaNode& node : graph.nodes()) {
        if (isSynchronizedNode(node.kind)) {
            return ::media::Status::failure(
                ::media::ErrorInfo::notInitialized(
                    "Synchronized runtime nodes require an A/V sync binding"));
        }
        for (const auto& [key, value] : node.options.values()) {
            if (key.ends_with(".sync_group")) {
                return ::media::Status::failure(
                    ::media::ErrorInfo::notInitialized(
                        "Synchronized runtime options require an A/V sync binding"));
            }
        }
    }
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
