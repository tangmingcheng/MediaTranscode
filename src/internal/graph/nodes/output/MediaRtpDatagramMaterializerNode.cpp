#include "internal/graph/nodes/output/MediaRtpDatagramMaterializerNode.h"

#include "internal/graph/nodes/output/MediaScheduledRtpSenderMaterializer.h"
#include "internal/graph/runtime/buffer/FFmpegCodecContextBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegCodecParametersBuffer.h"
#include "internal/graph/runtime/ffmpeg/FFmpegCodecParametersMaterializer.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/protocol/MediaProtocolTerminalGeneration.h"
#include "internal/graph/protocol/MediaProtocolPurgeInput.h"
#include <array>
#include "internal/graph/runtime/buffer/MediaPlaybackEpochActivatedBuffer.h"
#include "internal/graph/runtime/buffer/MediaDatagramTransportPlanBuffer.h"
#include "internal/graph/runtime/context/MediaGraphExecutionContext.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketView.h"
#include "internal/graph/sync/MediaScheduledAccessUnit.h"

extern "C" {
#include <libavcodec/avcodec.h>
}

#include <new>
#include <algorithm>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

::media::ErrorInfo invalid(const char* message)
{
    return ::media::ErrorInfo::invalidArgument(message);
}

std::pair<MediaDatagramProtocolEndpointRole,
          MediaDatagramProtocolEndpointRole>
endpointRoles(MediaScheduledStream stream) noexcept
{
    return stream == MediaScheduledStream::Video
        ? std::pair{MediaDatagramProtocolEndpointRole::VideoRtp,
                    MediaDatagramProtocolEndpointRole::VideoRtcp}
        : std::pair{MediaDatagramProtocolEndpointRole::AudioRtp,
                    MediaDatagramProtocolEndpointRole::AudioRtcp};
}

} // namespace

MediaRtpDatagramMaterializerNode::MediaRtpDatagramMaterializerNode(
    MediaNodeId nodeId,
    MediaProtocolOutputSessionKey plannedSessionKey,
    MediaScheduledRtpOutputPlan outputPlan,
    MediaSeparateRtpSdpRuntimePlan sdpPlan,
    MediaRtpDatagramMaterializerNodeDependencies dependencies,
    std::shared_ptr<MediaRtpMaterializerGenerationSession> generationSession)
    : FFmpegNodeRuntime(
          nodeId, staticKind(), "MediaRtpDatagramMaterializerNode"),
      m_generationSession(std::move(generationSession)),
      m_plannedSessionKey(std::move(plannedSessionKey)),
      m_outputPlan(std::move(outputPlan)),
      m_sdpPlan(std::move(sdpPlan)),
      m_dependencies(std::move(dependencies))
{
    m_generationState = std::make_shared<MediaProtocolOutputGenerationState>(
        std::string(generationPurgeIdentity()), m_generationSession);
}

::media::Result<std::unique_ptr<MediaRtpDatagramMaterializerNode>>
MediaRtpDatagramMaterializerNode::create(
    MediaNodeId nodeId,
    MediaProtocolOutputSessionKey plannedSessionKey,
    MediaScheduledRtpOutputPlan outputPlan,
    MediaSeparateRtpSdpRuntimePlan sdpPlan,
    MediaRtpDatagramMaterializerNodeDependencies dependencies,
    std::shared_ptr<MediaRtpMaterializerGenerationSession> generationSession)
{
    using Result = ::media::Result<
        std::unique_ptr<MediaRtpDatagramMaterializerNode>>;
    if (!nodeId.isValid() || !plannedSessionKey.valid() || !generationSession ||
        !dependencies.authority || !dependencies.packetizerFactory ||
        dependencies.authority->sessionKey() != plannedSessionKey ||
        !dependencies.authority->sharedNtpEpoch()) {
        return Result::failure(invalid(
            "RTP datagram materializer requires session, authority, and packetizer factory"));
    }
    try {
    auto node = std::unique_ptr<MediaRtpDatagramMaterializerNode>(
        new (std::nothrow) MediaRtpDatagramMaterializerNode(
            nodeId, std::move(plannedSessionKey), std::move(outputPlan),
            std::move(sdpPlan), std::move(dependencies), std::move(generationSession)));
    if (!node) {
        return Result::failure(::media::ErrorInfo::allocationFailed(
            "MediaRtpDatagramMaterializerNode"));
    }
    return Result::success(std::move(node));
    } catch (const std::bad_alloc&) {
        return Result::failure(::media::ErrorInfo::allocationFailed("Protocol materializer node state"));
    }
}

MediaNodeKind MediaRtpDatagramMaterializerNode::staticKind() noexcept
{
    return MediaNodeKind::RtpDatagramMaterializer;
}

std::string_view MediaRtpDatagramMaterializerNode::generationPurgeIdentity() const noexcept
{
    return m_outputPlan.stream == MediaScheduledStream::Video
        ? "rtp_video_materializer_generation_state" : "rtp_audio_materializer_generation_state";
}

::media::Status MediaRtpDatagramMaterializerNode::validatePorts(
    MediaGraphExecutionContext& context) const
{
    const auto* activation = context.findInputChannel(nodeId(), "activation");
    const auto* codec = context.findInputChannel(nodeId(), "codec");
    const auto* transport = context.findInputChannel(nodeId(), "transport_plan");
    const auto* scheduled = context.findInputChannel(nodeId(), "scheduled");
    const auto* description = context.findOutputChannel(nodeId(), "description");
    const auto* wire = context.findOutputChannel(nodeId(), "wire_batch");
    if (context.inputChannels(nodeId()).size() != 4 ||
        context.outputChannels(nodeId()).size() != 2 || !activation ||
        !codec || !transport || !scheduled || !description || !wire ||
        transport->binding().payloadKind !=
            MediaPayloadKind::DatagramTransportPlan ||
        wire->binding().payloadKind != MediaPayloadKind::WireDatagramBatch) {
        return ::media::Status::failure(invalid(
            "RTP datagram materializer requires activation, codec, transport, scheduled, description, and wire ports"));
    }
    return ::media::Status::success();
}

::media::Status MediaRtpDatagramMaterializerNode::start(
    MediaGraphExecutionContext& context)
{
    resetState();
    m_completedPurge.reset();
    auto reset = m_generationState->resetLifecycle();
    if (!reset) return reset;
    auto started = m_generationPurge->start(context.sharedNodeWakeup(nodeId()));
    if (!started) return started;
    auto valid = validatePorts(context);
    return valid ? FFmpegNodeRuntime::start(context) : valid;
}

::media::Result<bool> MediaRtpDatagramMaterializerNode::acquireBindings(
    MediaGraphExecutionContext& context)
{
    bool progressed = false;
    auto acquire = [&](const char* port, MediaBufferRef& target)
        -> ::media::Status {
        if (target) return ::media::Status::success();
        auto input = tryPopInputOptional(context, port);
        if (!input) return ::media::Status::failure(input.error());
        if (input.value()) {
            progressed = true;
            if (m_completedPurge) {
                if (const auto* activation = dynamic_cast<const MediaPlaybackEpochActivatedBuffer*>(input.value()->get());
                    activation && activation->groupKey().value() == m_plannedSessionKey.value() &&
                    activation->epoch().generation <= m_completedPurge->oldGeneration)
                    return ::media::Status::success();
                if (const auto* plan = dynamic_cast<const MediaDatagramTransportPlanBuffer*>(input.value()->get());
                    plan && plan->plan().shaping.sessionKey() == m_plannedSessionKey.value() &&
                    plan->plan().shaping.generation() <= m_completedPurge->oldGeneration)
                    return ::media::Status::success();
            }
            target = std::move(*input.value());
        }
        return ::media::Status::success();
    };
    if (auto status = acquire("activation", m_generationSession->data->activation); !status) {
        return ::media::Result<bool>::failure(status.error());
    }
    if (m_generationSession->data->activation && !m_generationSession->data->activationFacts) {
        auto activation = m_dependencies.authority->validateActivation(
            m_generationSession->data->activation);
        if (!activation) return ::media::Result<bool>::failure(activation.error());
        m_generationSession->data->activationFacts = activation.value();
    }
    if (auto status = acquire("codec", m_codec); !status) {
        return ::media::Result<bool>::failure(status.error());
    }
    if (const auto* contextMetadata = dynamic_cast<const FFmpegCodecContextBuffer*>(m_codec.get())) {
        if (!contextMetadata->context()) return ::media::Result<bool>::failure(invalid("RTP codec context metadata is empty"));
        auto snapshot = FFmpegCodecParametersMaterializer::snapshot(*contextMetadata->context());
        if (!snapshot) return ::media::Result<bool>::failure(snapshot.error());
        m_codec = std::move(snapshot).value();
    }
    if (auto status = acquire("transport_plan", m_generationSession->data->transportPlan); !status) {
        return ::media::Result<bool>::failure(status.error());
    }
    return ::media::Result<bool>::success(progressed);
}

::media::Status MediaRtpDatagramMaterializerNode::openProtocol(
    const AVPacket* configurationPacket)
{
    if (m_generationSession->data->packetizer || !m_generationSession->data->activationFacts || !m_codec || !m_generationSession->data->transportPlan) {
        return m_generationSession->data->packetizer
            ? ::media::Status::success()
            : ::media::Status::failure(::media::ErrorInfo::notInitialized(
                  "RTP protocol materializer bindings are incomplete"));
    }
    const auto* codec = dynamic_cast<const FFmpegCodecParametersBuffer*>(
        m_codec.get());
    const auto* transport = dynamic_cast<const MediaDatagramTransportPlanBuffer*>(
        m_generationSession->data->transportPlan.get());
    if (!codec || !codec->parameters() || !transport ||
        transport->plan().shaping.sessionKey() != m_plannedSessionKey.value() ||
        transport->plan().shaping.generation() != m_generationSession->data->activationFacts->generation) {
        return ::media::Status::failure(invalid(
            "RTP codec and datagram transport bindings differ from activation"));
    }
    auto permit = m_generationState->permitActivatedGeneration(*m_dependencies.authority,
        m_generationSession->data->activationFacts->generation,
        m_generationSession->data->activationFacts->completedTransitionSequence);
    if (!permit) return ::media::Status::failure(
        permit.error().code == ::media::ErrorCode::Cancelled
            ? ::media::ErrorInfo::wouldBlock("RTP materializer activation awaits generation authority")
            : permit.error());
    auto materialized = MediaScheduledRtpSenderMaterializer::materialize(
        m_outputPlan, m_sdpPlan, *codec->parameters(), m_codec->timeDescriptor().timeBase, configurationPacket,
        *m_dependencies.authority->sharedNtpEpoch(), *m_generationSession->data->activationFacts);
    if (!materialized) return ::media::Status::failure(materialized.error());
    m_generationSession->data->pendingDescription = materialized.value().releaseDescription();
    auto senderConfig = materialized.value().releaseSenderConfig();
    auto packetizer = m_dependencies.packetizerFactory->create(
        senderConfig.releaseStreamConfig(),
        [this](std::span<const std::uint8_t> bytes,
               std::size_t payloadOctets) {
            return collectPacketizedDatagram(bytes, payloadOctets);
        });
    if (!packetizer) return ::media::Status::failure(packetizer.error());
    auto opened = packetizer.value()->open();
    if (!opened) return opened;
    m_generationSession->data->packetizer = std::move(packetizer).value();
    return ::media::Status::success();
}

::media::Status MediaRtpDatagramMaterializerNode::collectPacketizedDatagram(
    std::span<const std::uint8_t> bytes,
    std::size_t payloadOctets)
{
    if (!m_generationSession->data->packetizedAccessUnit) {
        return ::media::Status::failure(invalid(
            "RTP packetizer callback has no prepaid collection"));
    }
    return m_generationSession->data->packetizedAccessUnit->append(bytes, payloadOctets);
}

::media::Status MediaRtpDatagramMaterializerNode::createWireMaterializer(
    MediaGraphExecutionContext& context,
    std::uint16_t initialSequence)
{
    if (m_generationSession->data->wireMaterializer) return ::media::Status::success();
    const auto* transport = dynamic_cast<const MediaDatagramTransportPlanBuffer*>(
        m_generationSession->data->transportPlan.get());
    if (!transport || !m_generationSession->data->activationFacts) {
        return ::media::Status::failure(::media::ErrorInfo::notInitialized(
            "RTP wire materializer has no activated transport plan"));
    }
    const auto [rtpRole, rtcpRole] = endpointRoles(m_outputPlan.stream);
    auto rtpEndpoint = transport->endpointId(rtpRole);
    auto rtcpEndpoint = transport->endpointId(rtcpRole);
    const auto* endpoint = rtpEndpoint
        ? transport->plan().shaping.endpoint(rtpEndpoint.value()) : nullptr;
    if (!rtpEndpoint || !rtcpEndpoint || !endpoint ||
        endpoint->maximumDatagramBytes !=
            m_outputPlan.packetization.maximumDatagramBytes()) {
        return ::media::Status::failure(invalid(
            "RTP protocol and deployment endpoint geometry differ"));
    }
    auto rtpDeadline = transport->plan().shaping.wireDeadlinePlan(
        rtpEndpoint.value());
    auto rtcpDeadline = transport->plan().shaping.wireDeadlinePlan(
        rtcpEndpoint.value());
    if (!rtpDeadline || !rtcpDeadline) {
        return ::media::Status::failure(
            !rtpDeadline ? rtpDeadline.error() : rtcpDeadline.error());
    }
    auto identity = MediaRtpDatagramRewriteIdentity::create(
        m_outputPlan.packetization.payloadType(), m_outputPlan.ssrc);
    if (!identity) return ::media::Status::failure(identity.error());
    auto mapper = MediaRtpOutputClockMapper::create(
        m_outputPlan.clockRate, m_outputPlan.baseTimestamp,
        m_generationSession->data->activationFacts->masterRelease);
    if (!mapper) return ::media::Status::failure(mapper.error());
    auto schedule = MediaRtcpSenderReportSchedule::create(
        m_generationSession->data->activationFacts->masterRelease, m_outputPlan.rtcpReporting,
        endpoint->maximumResidence, m_generationSession->data->activationFacts->generation,
        m_outputPlan.ssrc);
    if (!schedule) return ::media::Status::failure(schedule.error());
    auto created = MediaRtpWireDatagramMaterializer::create(
        MediaRtpWireDatagramMaterializerConfig{
            transport->plan().shaping.sessionKey(),
            transport->plan().shaping.serviceScope().scopeId,
            m_generationSession->data->activationFacts->generation, rtpEndpoint.value(),
            rtcpEndpoint.value(), rtpDeadline.value(),
            rtcpDeadline.value(), transport->globalSequence(),
            identity.value(), mapper.value(),
            *m_dependencies.authority->sharedNtpEpoch(),
            std::move(schedule).value(), m_outputPlan.cname,
            m_previousSender ? m_previousSender->nextRtpSequence : initialSequence,
            m_previousSender ? m_previousSender->packetCount : 0,
            m_previousSender ? m_previousSender->octetCount : 0,
            m_previousSender && m_previousSender->participated,
            m_previousSender ? m_previousSender->reportHistory : MediaRtcpReportHistory{},
            m_outputPlan.packetization.maximumDatagramBytes(),
            transport->plan().shaping.backlog().maximumDatagrams,
            transport->plan().shaping.batch(),
            context.sharedNodeWakeup(nodeId())});
    if (!created) return ::media::Status::failure(created.error());
    m_generationSession->data->wireMaterializer = std::move(created).value();
    return ::media::Status::success();
}

::media::Result<bool> MediaRtpDatagramMaterializerNode::discardPurgedScheduled(MediaBufferRef& buffer)
{
    if (!m_completedPurge || !buffer) return ::media::Result<bool>::success(false);
    std::optional<std::uint64_t> generation;
    if (const auto* scheduled = dynamic_cast<const MediaScheduledAccessUnit*>(buffer.get()))
        generation = scheduled->generation();
    else if (const auto* control = dynamic_cast<const MediaControlBuffer*>(buffer.get()))
        generation = control->generation();
    if (!generation || *generation == 0) return ::media::Result<bool>::failure(
        invalid("RTP materializer recovery requires generation-tagged scheduled input"));
    if (*generation > m_completedPurge->oldGeneration) return ::media::Result<bool>::success(false);
    buffer.reset();
    return ::media::Result<bool>::success(true);
}

::media::Result<MediaNodeProcessResult>
MediaRtpDatagramMaterializerNode::processAccessUnit(
    MediaGraphExecutionContext& context)
{
    auto& session = *m_generationSession->data;
    // A retained input has not yet acquired protocol state. Keep the RTCP
    // timer live until packetization starts, including retries of a report.
    if (session.wireMaterializer && !session.packetizedAccessUnit) {
        auto now = m_dependencies.authority->now();
        if (!now) return processProgress(::media::Status::failure(now.error()));
        if (session.pendingPreparation || now.value() >= session.wireMaterializer->nextReportDeadline()) {
            auto permit = m_dependencies.authority->reserveCommit(session.activationFacts->generation);
            if (!permit) return permit.error().code == ::media::ErrorCode::Cancelled
                ? processWaiting() : processProgress(::media::Status::failure(permit.error()));
            if (!session.pendingPreparation) {
                auto report = session.wireMaterializer->preparePeriodicReport(now.value());
                if (!report) return processProgress(::media::Status::failure(report.error()));
                if (report.value()) session.pendingPreparation.emplace(std::move(*report.value()));
            }
            if (session.pendingPreparation) {
                auto completedAt = m_dependencies.authority->now();
                if (!completedAt) return processProgress(::media::Status::failure(completedAt.error()));
                auto wire = session.wireMaterializer->complete(*session.pendingPreparation, completedAt.value());
                if (!wire) return processProgress(::media::Status::failure(wire.error()));
                session.pendingPreparation.reset();
                return processProgress(session.pendingWireOutputs.stage(std::move(wire).value()));
            }
        }
    }
    if (!m_generationSession->data->pendingAccessUnit && m_generationSession->data->stagedConfigurationAccessUnit) {
        m_generationSession->data->pendingAccessUnit = std::move(m_generationSession->data->stagedConfigurationAccessUnit);
    }
    if (!m_generationSession->data->pendingAccessUnit) {
        auto popped = tryPopInputOptional(context, "scheduled");
        if (!popped) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                popped.error());
        }
        if (!popped.value()) {
            if (!session.wireMaterializer) return processWaiting();
            return ::media::Result<MediaNodeProcessResult>::success({
                MediaNodeProcessState::Waiting, m_dependencies.authority->deadlineWait(
                    session.wireMaterializer->nextReportDeadline(), MediaNodeDeadlineWakePolicy::InputOrDeadline)});
        }
        m_generationSession->data->pendingAccessUnit = std::move(*popped.value());
    }
    auto discarded = discardPurgedScheduled(m_generationSession->data->pendingAccessUnit);
    if (!discarded) return processProgress(::media::Status::failure(discarded.error()));
    if (discarded.value()) return processProgress();
    if (const auto* control = dynamic_cast<const MediaControlBuffer*>(
            m_generationSession->data->pendingAccessUnit.get())) {
        auto terminal = classifyProtocolTerminalGeneration(*control, m_generationSession->data->activationFacts->generation,
            m_dependencies.authority->streamSet(), m_completedPurge);
        if (!terminal) return processProgress(::media::Status::failure(terminal.error()));
        if (!terminal.value()) {
            m_generationSession->data->pendingAccessUnit.reset();
            return processProgress();
        }
        m_generationSession->data->terminal = std::move(m_generationSession->data->pendingAccessUnit);
        return finishProtocol(context);
    }

    const auto* scheduled = dynamic_cast<const MediaScheduledAccessUnit*>(
        m_generationSession->data->pendingAccessUnit.get());
    const AVPacket* packet = scheduled
        ? FFmpegPacketView::packet(scheduled->media()) : nullptr;
    if (!scheduled || !packet || scheduled->stream() != m_outputPlan.stream ||
        !m_generationSession->data->activationFacts ||
        scheduled->generation() != m_generationSession->data->activationFacts->generation ||
        scheduled->dispatchOnMaster() < scheduled->emitOnMaster()) {
        return ::media::Result<MediaNodeProcessResult>::failure(invalid(
            "RTP protocol materializer rejects access-unit generation, stream, packet, or timing"));
    }
    // Global wire admission is serial. Retain the AU here until its planned
    // release so future media cannot take a ticket ahead of a due peer.
    if (!session.packetizedAccessUnit) {
        const auto release = scheduled->emitOnMaster();
        const bool reportFirst = session.wireMaterializer &&
            session.wireMaterializer->nextReportDeadline() <= release;
        const auto wake = reportFirst ? session.wireMaterializer->nextReportDeadline() : release;
        auto now = m_dependencies.authority->now();
        if (!now) return processProgress(::media::Status::failure(now.error()));
        if (reportFirst || now.value() < wake) {
            return ::media::Result<MediaNodeProcessResult>::success({
                MediaNodeProcessState::Waiting, m_dependencies.authority->deadlineWait(
                    wake, MediaNodeDeadlineWakePolicy::DeadlineOrCancellation)});
        }
    }
    auto publication = m_dependencies.authority->reserveCommit(scheduled->generation());
    if (!publication) return publication.error().code == ::media::ErrorCode::Cancelled
        ? processWaiting() : processProgress(::media::Status::failure(publication.error()));
    std::optional<MediaProtocolOutputCommitReservation> materializationPermit(std::move(publication).value());
    auto& data = *m_generationSession->data;
    if (!data.packetizedAccessUnit) {
        const auto* transport = dynamic_cast<const MediaDatagramTransportPlanBuffer*>(data.transportPlan.get());
        if (!transport) return processProgress(::media::Status::failure(invalid("RTP collection has no transport plan")));
        const auto role = endpointRoles(m_outputPlan.stream).first;
        const auto& products = transport->plan().rawRtpStorage;
        const auto product = std::find_if(products.begin(), products.end(),
            [role](const auto& item) { return item.role == role; });
        const auto& emission = m_outputPlan.packetization.emissionContract();
        if (product == products.end() || !transport->plan().shaping.backlog().commitBeforeNextReservation ||
            product->maximumMediaDatagrams != emission.maximumDatagramsPerAccessUnit() ||
            product->maximumDatagramBytes != emission.maximumDatagramBytes())
            return processProgress(::media::Status::failure(invalid("RTP collection differs from its planned storage product")));
        auto reservation = transport->globalSequence()->storageResource()->reserveStorage(
            product->reservationBytes, MediaStorageAdmission::Backpressure);
        if (!reservation) return processProgress(::media::Status::failure(reservation.error()));
        data.wirePreparationReservation.emplace(std::move(reservation).value());
        auto collection = MediaRtpAccessUnitCollection::prepare(transport->globalSequence()->storageResource(),
            *data.wirePreparationReservation, product->maximumMediaDatagrams, product->maximumDatagramBytes,
            scheduled->presentationOnMaster(), scheduled->emitOnMaster());
        if (!collection) return processProgress(::media::Status::failure(collection.error()));
        if (data.wirePreparationReservation->bytes() != product->wirePreparationBytes)
            return processProgress(::media::Status::failure(invalid("RTP collector consumed a different planned footprint")));
        data.packetizedAccessUnit.emplace(std::move(collection).value());
    }
    if (!data.packetizedAccessUnit->sealed()) {
        auto mapper = MediaRtpOutputClockMapper::create(
            m_outputPlan.clockRate, m_outputPlan.baseTimestamp,
            m_generationSession->data->activationFacts->masterRelease);
        if (!mapper) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                mapper.error());
        }
        auto timestamp = mapper.value().map(
            scheduled->presentationOnMaster());
        if (!timestamp) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                timestamp.error());
        }
        auto packetized = m_generationSession->data->packetizer->writeAccessUnit(
            *packet, timestamp.value(), data.packetizedAccessUnit->scratch());
        if (!packetized) return processProgress(packetized);
        auto sealed = data.packetizedAccessUnit->seal(
            scheduled->stream() == MediaScheduledStream::Video && (packet->flags & AV_PKT_FLAG_KEY) != 0
                ? MediaWireMediaBoundary::VideoRandomAccessUnitEnd
                : scheduled->stream() == MediaScheduledStream::Video
                    ? MediaWireMediaBoundary::VideoMedia : MediaWireMediaBoundary::None);
        if (!sealed) return processProgress(sealed);
        auto datagrams = data.packetizedAccessUnit->datagrams();
        if (!datagrams) return processProgress(::media::Status::failure(datagrams.error()));
        const auto first = datagrams.value().front().bytes;
        const auto initialSequence = static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(first[2]) << 8) | static_cast<std::uint16_t>(first[3]));
        auto wireReady = createWireMaterializer(context, initialSequence);
        if (!wireReady) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                wireReady.error());
        }
    }
    auto materializedAt = m_dependencies.authority->now();
    if (!materializedAt) return ::media::Result<MediaNodeProcessResult>::failure(materializedAt.error());
    auto& pending = m_generationSession->data->pendingPreparation;
    if (!pending) {
        auto views = data.packetizedAccessUnit->datagrams();
        if (!views) return processProgress(::media::Status::failure(views.error()));
        if (!data.wirePreparationReservation)
            return processProgress(::media::Status::failure(invalid("RTP wire preparation lost its prepaid reservation")));
        auto prepared = m_generationSession->data->wireMaterializer->prepareBatch(
            MediaRtpWireInputBatch(views.value()), {}, materializedAt.value(), &*data.wirePreparationReservation);
        if (!prepared) return ::media::Result<MediaNodeProcessResult>::failure(prepared.error());
        pending.emplace(std::move(prepared).value());
        data.wirePreparationReservation.reset();
    }
    auto completionAt = m_dependencies.authority->now();
    if (!completionAt) return ::media::Result<MediaNodeProcessResult>::failure(completionAt.error());
    auto wire = m_generationSession->data->wireMaterializer->complete(*pending, completionAt.value());
    if (!wire) return ::media::Result<MediaNodeProcessResult>::failure(wire.error());
    pending.reset();
    m_generationSession->data->pendingAccessUnit.reset();
    data.packetizedAccessUnit.reset();
    auto staged = m_generationSession->data->pendingWireOutputs.stage(std::move(wire).value());
    if (!staged) return processProgress(staged);
    materializationPermit.reset();
    auto emitted = emitOutput(
        context, "wire_batch", m_generationSession->data->pendingWireOutputs.front());
    return emitted ? processProgress() : processProgress(std::move(emitted));
}

::media::Result<MediaNodeProcessResult>
MediaRtpDatagramMaterializerNode::process(MediaGraphExecutionContext& context)
{
    if (auto purge = m_generationPurge->pending()) {
        auto activation = m_dependencies.authority->currentActivation();
        if (!activation || activation.value().generation != purge->oldGeneration)
            return processProgress(::media::Status::failure(activation
                ? invalid("Materializer purge differs from the globally revoked generation") : activation.error()));
        ::media::Status status = ::media::Status::success();
        if (const auto* transport = dynamic_cast<const MediaDatagramTransportPlanBuffer*>(
                m_generationSession->data->transportPlan.get())) {
            status = authorizeProtocolPurgeInput(m_generationSession->data->transportPlan,
                m_plannedSessionKey, *purge, m_completedPurge);
        }
        if (status) {
            static constexpr std::array<const char*, 3> ports{"activation", "transport_plan", "scheduled"};
            for (const auto* port : ports) {
                while (status) {
                    auto input = tryPopInputOptional(context, port);
                    if (!input) { status = ::media::Status::failure(input.error()); break; }
                    if (!input.value()) break;
                    status = authorizeProtocolPurgeInput(*input.value(), m_plannedSessionKey, *purge, m_completedPurge);
                }
                if (!status) break;
            }
        }
        if (status && m_generationSession->data->wireMaterializer) {
            auto sender = m_generationSession->data->wireMaterializer->snapshot();
            if (!sender) status = ::media::Status::failure(sender.error());
            else if (!sender.value().committedPrefixValid || sender.value().terminalCommitted)
                status = ::media::Status::failure(invalid("Cannot resume a failed or terminated RTP sender"));
            else m_previousSender = sender.value();
        }
        if (status) {
            cancelPendingOutputTransfer();
            status = m_generationState->purge(*purge);
        }
        if (status) m_completedPurge = *purge;
        auto completed = m_generationPurge->complete(*purge, status);
        if (!completed) return processProgress(completed);
        return processProgress(status);
    }
    return FFmpegNodeRuntime::process(context);
}

::media::Result<MediaOutputCommitReservation>
MediaRtpDatagramMaterializerNode::reserveOutputCommit(const MediaBufferRef& buffer) const
{
    using Result = ::media::Result<MediaOutputCommitReservation>;
    const auto& facts = m_generationSession->data->activationFacts;
    std::optional<std::uint64_t> generation = facts ? std::optional(facts->generation) : std::nullopt;
    if (const auto* wire = dynamic_cast<const MediaWireDatagramBatchBuffer*>(buffer.get());
        wire && (!generation || wire->generation() != *generation))
        return Result::failure(invalid("RTP materializer wire publication differs from active generation"));
    if (!generation) return Result::failure(invalid("Protocol materializer publication lacks its active plan"));
    auto reserved = m_generationState->reserveCommit(*m_dependencies.authority, *generation);
    if (!reserved) {
        // Revocation precedes delivery of the owner-thread purge request.
        // Keep the bounded output until that request authorizes cancellation.
        return Result::failure(reserved.error().code == ::media::ErrorCode::Cancelled
            ? ::media::ErrorInfo::wouldBlock("Protocol materializer publication awaits generation purge")
            : reserved.error());
    }
    return Result::success(MediaOutputCommitReservation::hold(std::move(reserved).value()));
}

::media::Result<MediaNodeProcessResult>
MediaRtpDatagramMaterializerNode::onProcess(
    MediaGraphExecutionContext& context)
{
    if (m_generationSession->data->pendingDescription) {
        auto emitted = emitOutput(
            context, "description", m_generationSession->data->pendingDescription);
        return emitted ? processProgress()
                       : processProgress(std::move(emitted));
    }
    if (!m_generationSession->data->pendingWireOutputs.empty()) {
        auto emitted = emitOutput(
            context, "wire_batch", m_generationSession->data->pendingWireOutputs.front());
        return emitted ? processProgress()
                       : processProgress(std::move(emitted));
    }
    if (m_generationSession->data->terminal) return finishProtocol(context);
    auto bindings = acquireBindings(context);
    if (!bindings) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            bindings.error());
    }
    if (!m_generationSession->data->activationFacts || !m_codec || !m_generationSession->data->transportPlan) {
        return bindings.value() ? processProgress() : processWaiting();
    }
    if (!m_generationSession->data->packetizer) {
        const auto* codec = dynamic_cast<const FFmpegCodecParametersBuffer*>(
            m_codec.get());
        const bool needsAccessUnit = codec && codec->parameters() &&
            (m_outputPlan.packetization.packetizationMode() ==
                 MediaScheduledRtpPacketizationMode::H264AnnexB ||
             m_outputPlan.packetization.packetizationMode() ==
                 MediaScheduledRtpPacketizationMode::HevcAnnexB) &&
            (!codec->parameters()->extradata ||
             codec->parameters()->extradata_size <= 0);
        const AVPacket* configurationPacket = nullptr;
        if (needsAccessUnit) {
            auto input = tryPopInputOptional(context, "scheduled");
            if (!input) {
                return ::media::Result<MediaNodeProcessResult>::failure(
                    input.error());
            }
            if (!input.value()) return processWaiting();
            m_generationSession->data->stagedConfigurationAccessUnit = std::move(*input.value());
            auto discarded = discardPurgedScheduled(m_generationSession->data->stagedConfigurationAccessUnit);
            if (!discarded) return processProgress(::media::Status::failure(discarded.error()));
            if (discarded.value()) return processProgress();
            if (m_generationSession->data->stagedConfigurationAccessUnit->isEof()) {
                m_generationSession->data->terminal = std::move(m_generationSession->data->stagedConfigurationAccessUnit);
                return finishProtocol(context);
            }
            const auto* scheduled =
                dynamic_cast<const MediaScheduledAccessUnit*>(
                    m_generationSession->data->stagedConfigurationAccessUnit.get());
            configurationPacket = scheduled
                ? FFmpegPacketView::packet(scheduled->media()) : nullptr;
            if (!configurationPacket) {
                return ::media::Result<MediaNodeProcessResult>::failure(
                    invalid("RTP configuration requires first access unit"));
            }
        }
        auto opened = openProtocol(configurationPacket);
        if (!opened) {
            return processProgress(::media::Status::failure(opened.error()));
        }
        auto emitted = emitOutput(
            context, "description", m_generationSession->data->pendingDescription);
        return emitted ? processProgress() : processProgress(std::move(emitted));
    }
    if (!m_generationSession->data->descriptionEmitted) return processWaiting();
    return processAccessUnit(context);
}

::media::Status MediaRtpDatagramMaterializerNode::commitReservedOutput(
    const MediaBufferRef& buffer)
{
    if (m_generationSession->data->pendingDescription && buffer == m_generationSession->data->pendingDescription) {
        m_generationSession->data->descriptionEmitted = true;
        m_generationSession->data->pendingDescription.reset();
        return ::media::Status::success();
    }
    if (!m_generationSession->data->pendingWireOutputs.empty() &&
        buffer == m_generationSession->data->pendingWireOutputs.front()) {
        m_generationSession->data->pendingWireOutputs.pop_front();
        return ::media::Status::success();
    }
    return ::media::Status::failure(::media::ErrorInfo::cancelled(
        "RTP materializer output commit differs from pending output"));
}

::media::Result<MediaNodeProcessResult>
MediaRtpDatagramMaterializerNode::finishProtocol(MediaGraphExecutionContext& context)
{
    const auto generation = m_generationSession->data->activationFacts->generation;
    const auto* control = dynamic_cast<const MediaControlBuffer*>(m_generationSession->data->terminal.get());
    if (!control) return processProgress(::media::Status::failure(invalid("Protocol terminal buffer is absent")));
    auto terminal = classifyProtocolTerminalGeneration(*control, generation, m_dependencies.authority->streamSet(), m_completedPurge);
    if (!terminal) return processProgress(::media::Status::failure(terminal.error()));
    if (!terminal.value()) { m_generationSession->data->terminal.reset(); return processProgress(); }
    if (!m_generationSession->data->terminalReportPrepared) {
        auto publication = m_dependencies.authority->reserveCommit(generation);
        if (!publication) return publication.error().code == ::media::ErrorCode::Cancelled
            ? processWaiting() : processProgress(::media::Status::failure(publication.error()));
        if (auto* rtp = m_generationSession->data->wireMaterializer ? &*m_generationSession->data->wireMaterializer : nullptr) {
            auto& pending = m_generationSession->data->pendingPreparation;
            if (!pending) {
                auto now = m_dependencies.authority->now();
                if (!now) return processProgress(::media::Status::failure(now.error()));
                auto report = rtp->prepareTerminalReport(now.value(), now.value(), now.value());
                if (!report) return processProgress(::media::Status::failure(report.error()));
                if (report.value()) pending.emplace(std::move(*report.value()));
            }
            if (pending) {
                auto now = m_dependencies.authority->now();
                if (!now) return processProgress(::media::Status::failure(now.error()));
                auto completed = rtp->complete(*pending, now.value());
                if (!completed) return processProgress(::media::Status::failure(completed.error()));
                pending.reset();
                auto staged = m_generationSession->data->pendingWireOutputs.stage(std::move(completed).value());
                if (!staged) return processProgress(staged);
            }
        }
        m_generationSession->data->terminalReportPrepared = true;
    }
    if (!m_generationSession->data->pendingWireOutputs.empty())
        return processProgress(emitOutput(context, "wire_batch", m_generationSession->data->pendingWireOutputs.front()));
    auto* wire = context.findOutputChannel(nodeId(), "wire_batch");
    if (!wire) return ::media::Result<MediaNodeProcessResult>::failure(invalid(
        "protocol termination requires its planned wire output"));
    auto publication = m_dependencies.authority->reserveCommit(generation);
    if (!publication) return publication.error().code == ::media::ErrorCode::Cancelled
        ? processWaiting() : processProgress(::media::Status::failure(publication.error()));
    return processFinished(wire->closeWithTerminal(m_generationSession->data->terminal));
}

::media::Status MediaRtpDatagramMaterializerNode::stop(
    MediaGraphExecutionContext& context)
{
    m_generationPurge->stop();
    resetState();
    return FFmpegNodeRuntime::stop(context);
}

void MediaRtpDatagramMaterializerNode::abort(
    MediaGraphExecutionContext& context) noexcept
{
    m_generationPurge->stop();
    resetState();
    FFmpegNodeRuntime::abort(context);
}

void MediaRtpDatagramMaterializerNode::resetState() noexcept
{
    m_previousSender.reset();
    cancelPendingOutputTransfer();
    m_generationSession->data->pendingPreparation.reset();
    m_generationSession->data->packetizedAccessUnit.reset();
    m_generationSession->data->wirePreparationReservation.reset();
    m_generationSession->data->wireMaterializer.reset();
    m_generationSession->data->packetizer.reset();
    m_generationSession->data->pendingDescription.reset();
    m_generationSession->data->pendingWireOutputs.clear();
    m_generationSession->data->terminal.reset();
    m_generationSession->data->terminalReportPrepared = false;
    m_generationSession->data->descriptionEmitted = false;
    m_generationSession->data->stagedConfigurationAccessUnit.reset();
    m_generationSession->data->pendingAccessUnit.reset();
    m_generationSession->data->transportPlan.reset();
    m_codec.reset();
    m_generationSession->data->activationFacts.reset();
    m_generationSession->data->activation.reset();
}

} // namespace media::ffmpeg::graph
