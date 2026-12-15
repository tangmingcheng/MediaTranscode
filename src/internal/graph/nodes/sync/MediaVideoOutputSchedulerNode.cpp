#include "internal/graph/nodes/sync/MediaVideoOutputSchedulerNode.h"

#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/nodes/MediaRequiredNodeOptions.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketView.h"
#include "internal/graph/sync/MediaOutputSchedule.h"
#include "internal/graph/sync/MediaScheduledAccessUnit.h"

#include <algorithm>
#include <sstream>

namespace media::ffmpeg::graph {

MediaVideoOutputSchedulerNode::MediaVideoOutputSchedulerNode(
    MediaNodeId nodeId,
    std::shared_ptr<MediaVideoProtocolOutputRuntimeAuthority> authority)
    : FFmpegNodeRuntime(
          nodeId, staticKind(), "MediaVideoOutputSchedulerNode"),
      m_authority(std::move(authority))
{
}

MediaNodeKind MediaVideoOutputSchedulerNode::staticKind() noexcept
{
    return MediaNodeKind::VideoOutputScheduler;
}

::media::Status MediaVideoOutputSchedulerNode::start(
    MediaGraphExecutionContext& context)
{
    resetState();
    auto configured = configure(context);
    if (!configured) return configured;
    m_startedAt = std::chrono::steady_clock::now();
    return FFmpegNodeRuntime::start(context);
}

::media::Status MediaVideoOutputSchedulerNode::configure(
    MediaGraphExecutionContext& context)
{
    const auto* options = nodeOptions(context);
    auto requireKeyFrame = requiredBoolNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.require_key_frame");
    auto maximumWait = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.maximum_wait_ns");
    auto packetCapacity = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.packet_capacity");
    auto maximumUnitBytes = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.maximum_unit_bytes");
    auto byteCapacity = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.startup.byte_capacity");
    auto sourceNumerator = requiredPositiveIntNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.source_time_base.num");
    auto sourceDenominator = requiredPositiveIntNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.source_time_base.den");
    auto frameRateNumerator = requiredPositiveIntNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.output_frame_rate.num");
    auto frameRateDenominator = requiredPositiveIntNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.output_frame_rate.den");
    auto packetTimeBaseNumerator = requiredPositiveIntNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.packet_time_base.num");
    auto packetTimeBaseDenominator = requiredPositiveIntNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.packet_time_base.den");
    auto packetTimingMode = requiredNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.packet_timing_mode");
    auto lookahead = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.maximum_cadence_lookahead_ns");
    if (!lookahead) return ::media::Status::failure(lookahead.error());
    m_maximumCadenceLookahead = MediaRunningTime::fromNanoseconds(lookahead.value());
    auto transportLead = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.transport_lead_ns");
    auto protocolPreparationLead = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.protocol_preparation_lead_ns");
    auto activationLead = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.activation_lead_ns");
    auto pacingEnabled = requiredBoolNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.pacing_enabled");
    auto initialGeneration = requiredPositiveInt64NodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "video_scheduler.initial_generation");
    auto session = requiredNodeOption(
        options, "MediaVideoOutputSchedulerNode",
        "protocol_output.session");
    if (!requireKeyFrame || !maximumWait || !packetCapacity ||
        !maximumUnitBytes || !byteCapacity || !sourceNumerator ||
        !sourceDenominator || !frameRateNumerator ||
        !frameRateDenominator || !packetTimeBaseNumerator ||
        !packetTimeBaseDenominator || !packetTimingMode ||
        !transportLead || !protocolPreparationLead || !activationLead ||
        !pacingEnabled ||
        !initialGeneration || !session) {
        const auto& error = !requireKeyFrame ? requireKeyFrame.error()
            : !maximumWait ? maximumWait.error()
            : !packetCapacity ? packetCapacity.error()
            : !maximumUnitBytes ? maximumUnitBytes.error()
            : !byteCapacity ? byteCapacity.error()
            : !sourceNumerator ? sourceNumerator.error()
            : !sourceDenominator ? sourceDenominator.error()
            : !frameRateNumerator ? frameRateNumerator.error()
            : !frameRateDenominator ? frameRateDenominator.error()
            : !packetTimeBaseNumerator ? packetTimeBaseNumerator.error()
            : !packetTimeBaseDenominator ? packetTimeBaseDenominator.error()
            : !packetTimingMode ? packetTimingMode.error()
            : !transportLead ? transportLead.error()
            : !protocolPreparationLead ? protocolPreparationLead.error()
            : !activationLead ? activationLead.error()
            : !pacingEnabled ? pacingEnabled.error()
            : !initialGeneration ? initialGeneration.error()
            : session.error();
        return ::media::Status::failure(error);
    }
    if (!pacingEnabled.value() || !m_authority ||
        m_authority->streamSet() != MediaTranscodeStreamSet::VideoOnly ||
        m_authority->sessionKey().value() != session.value()) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "VideoOnly scheduler requires its exact protocol output authority"));
    }
    const auto inputs = context.inputChannels(nodeId());
    const auto outputs = context.outputChannels(nodeId());
    if (inputs.size() != 1 || outputs.size() < 2 ||
        !context.findInputChannel(nodeId(), "video") ||
        !context.findOutputChannel(nodeId(), "activation") ||
        !context.findOutputChannel(nodeId(), "scheduled_video")) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "VideoOnly scheduler requires one video input and connected activation/scheduled outputs"));
    }
    m_requireKeyFrame = requireKeyFrame.value();
    m_maximumStartupWait =
        MediaRunningTime::fromNanoseconds(maximumWait.value());
    m_packetCapacity = static_cast<std::size_t>(packetCapacity.value());
    m_maximumUnitBytes = static_cast<std::uint64_t>(maximumUnitBytes.value());
    m_byteCapacity = static_cast<std::uint64_t>(byteCapacity.value());
    if (m_maximumUnitBytes > m_byteCapacity) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "VideoOnly scheduler startup bounds are inconsistent"));
    }
    m_transportLead =
        MediaRunningTime::fromNanoseconds(transportLead.value());
    m_protocolPreparationLead = MediaRunningTime::fromNanoseconds(
        protocolPreparationLead.value());
    m_activationLead =
        MediaRunningTime::fromNanoseconds(activationLead.value());
    if (m_protocolPreparationLead > m_transportLead ||
        m_activationLead < m_transportLead) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "VideoOnly protocol preparation lead exceeds its transport schedule"));
    }
    m_sourceTimeBase =
        MediaRational{sourceNumerator.value(), sourceDenominator.value()};
    m_outputFrameRate = MediaRational{
        frameRateNumerator.value(), frameRateDenominator.value()};
    m_packetTimeBase = MediaRational{
        packetTimeBaseNumerator.value(), packetTimeBaseDenominator.value()};
    if (packetTimingMode.value() == "packet_duration") {
        m_packetTimingMode = PacketTimingMode::PacketDuration;
        if (m_packetTimeBase.num != m_sourceTimeBase.num ||
            m_packetTimeBase.den != m_sourceTimeBase.den) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "VideoOnly source timing mode requires the source time base"));
        }
    } else if (packetTimingMode.value() == "planned_cadence") {
        m_packetTimingMode = PacketTimingMode::PlannedCadence;
        if (m_packetTimeBase.num != m_outputFrameRate.den ||
            m_packetTimeBase.den != m_outputFrameRate.num) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "VideoOnly cadence timing mode requires the inverse output frame rate"));
        }
    } else {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "VideoOnly scheduler received an unknown packet timing mode"));
    }
    m_initialGeneration = static_cast<std::uint64_t>(
        initialGeneration.value());
    m_configured = true;
    return ::media::Status::success();
}

::media::Status MediaVideoOutputSchedulerNode::validateStartupDeadline() const
{
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now() - m_startedAt);
    if (elapsed.count() <= m_maximumStartupWait.nanoseconds()) {
        return ::media::Status::success();
    }
    return ::media::Status::failure(::media::ErrorInfo::ioFailure(
        "VideoOnly scheduler exceeded the planner startup deadline"));
}

::media::Result<MediaBufferRef> MediaVideoOutputSchedulerNode::schedule(
    MediaBufferRef media)
{
    const auto& timeBase = media->timeDescriptor().timeBase;
    auto presentation = MediaRunningTime::checkedFromTicks(
        media->pts(), timeBase.num, timeBase.den);
    auto dispatch = MediaRunningTime::checkedFromTicks(
        media->dts(), timeBase.num, timeBase.den);
    if (!presentation || !dispatch || !m_sourceStart || !m_masterRelease) {
        return ::media::Result<MediaBufferRef>::failure(
            !presentation ? presentation.error()
            : !dispatch ? dispatch.error()
            : ::media::ErrorInfo::notInitialized(
                  "VideoOnly scheduler has no active source/master origin"));
    }
    if (m_lastDispatch && dispatch.value() <= *m_lastDispatch) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly scheduler rejects non-monotonic decode timestamps"));
    }
    auto presentationOffset =
        presentation.value().checkedSubtract(*m_sourceStart);
    auto dispatchOffset = dispatch.value().checkedSubtract(*m_sourceStart);
    if (!presentationOffset || !dispatchOffset) {
        return ::media::Result<MediaBufferRef>::failure(
            presentationOffset ? dispatchOffset.error()
                               : presentationOffset.error());
    }
    if (m_packetTimingMode == PacketTimingMode::PlannedCadence && m_lastDispatch) {
        const auto* packet = FFmpegPacketView::packetBuffer(media);
        if (!packet || !packet->encodedAt()) {
            return ::media::Result<MediaBufferRef>::failure(::media::ErrorInfo::notInitialized(
                "Video cadence scheduler requires encoder completion time"));
        }
        // Project the source cadence into the preparation window of this AU.
        // Using producer time leaves downstream queue delay chargeable to the
        // original deadline. Move PTS and DTS together before publication.
        // Invert the steady-state release schedule at encoder completion:
        // release = dispatch - transport lead - protocol preparation lead.
        // Startup preroll applies only when activating the master clock.
        auto emitReady = m_authority->timeAt(*packet->encodedAt()).checkedAdd(
            m_protocolPreparationLead);
        if (!emitReady) return ::media::Result<MediaBufferRef>::failure(emitReady.error());
        auto earliest = emitReady.value().checkedAdd(m_transportLead);
        if (!earliest) return ::media::Result<MediaBufferRef>::failure(earliest.error());
        auto latest = earliest.value().checkedAdd(m_maximumCadenceLookahead);
        auto nominal = m_masterRelease->checkedAdd(dispatchOffset.value());
        if (!latest || !nominal)
            return ::media::Result<MediaBufferRef>::failure(latest ? nominal.error() : latest.error());
        if (nominal.value() > latest.value()) {
            const auto excess = nominal.value().checkedSubtract(latest.value());
            if (!excess) return ::media::Result<MediaBufferRef>::failure(excess.error());
            ++m_nominalBeyondLookaheadCount;
            m_maximumNominalBeyondLookaheadNs = (std::max)(
                m_maximumNominalBeyondLookaheadNs, excess.value().nanoseconds());
        }
        auto projected = nominal.value().checkedAdd(m_cadenceOffset);
        if (!projected) return ::media::Result<MediaBufferRef>::failure(projected.error());
        // A missing source interval may be absorbed before publication, but
        // two consecutive encoded pictures still need their presentation slot.
        auto elapsed = dispatch.value().checkedSubtract(*m_lastDispatch);
        auto slot = MediaRunningTime::checkedFromTicks(
            1, m_packetTimeBase.num, m_packetTimeBase.den);
        if (!elapsed || !slot)
            return ::media::Result<MediaBufferRef>::failure(elapsed ? slot.error() : elapsed.error());
        auto skipped = elapsed.value().checkedSubtract((std::min)(slot.value(), elapsed.value()));
        if (!skipped) return ::media::Result<MediaBufferRef>::failure(skipped.error());
        auto continuityFloor = projected.value().checkedSubtract(skipped.value());
        if (!continuityFloor) return ::media::Result<MediaBufferRef>::failure(continuityFloor.error());
        auto mapped = (std::max)(continuityFloor.value(),
            std::clamp(projected.value(), earliest.value(), latest.value()));
        if (mapped > latest.value()) {
            const auto excess = mapped.checkedSubtract(latest.value());
            if (!excess) return ::media::Result<MediaBufferRef>::failure(excess.error());
            ++m_mappedBeyondLookaheadCount;
            m_maximumMappedBeyondLookaheadNs = (std::max)(
                m_maximumMappedBeyondLookaheadNs, excess.value().nanoseconds());
        }
        auto offset = mapped.checkedSubtract(nominal.value());
        if (!offset) return ::media::Result<MediaBufferRef>::failure(offset.error());
        m_cadenceOffset = offset.value();
    }
    auto release = m_masterRelease->checkedAdd(m_cadenceOffset);
    if (!release) return ::media::Result<MediaBufferRef>::failure(release.error());
    auto presentationOnMaster = release.value().checkedAdd(presentationOffset.value());
    auto dispatchOnMaster = release.value().checkedAdd(dispatchOffset.value());
    if (!presentationOnMaster || !dispatchOnMaster) {
        return ::media::Result<MediaBufferRef>::failure(
            presentationOnMaster ? dispatchOnMaster.error()
                                 : presentationOnMaster.error());
    }
    auto outputSchedule = MediaOutputSchedule::create(
        presentationOnMaster.value(), dispatchOnMaster.value(),
        m_transportLead);
    if (!outputSchedule) {
        return ::media::Result<MediaBufferRef>::failure(
            outputSchedule.error());
    }
    if (!m_packetTimingMode) {
        return ::media::Result<MediaBufferRef>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly scheduler has no packet timing mode"));
    }
    ::media::Result<MediaRunningTime> duration =
        *m_packetTimingMode == PacketTimingMode::PacketDuration
        ? (media->duration() > 0
            ? MediaRunningTime::checkedFromTicks(
                  media->duration(), timeBase.num, timeBase.den)
            : ::media::Result<MediaRunningTime>::failure(
                  ::media::ErrorInfo::invalidArgument(
                      "VideoOnly packet-duration mode requires a positive packet duration")))
        : MediaRunningTime::checkedFromTicks(
              1, m_packetTimeBase.num, m_packetTimeBase.den);
    if (!duration) {
        return ::media::Result<MediaBufferRef>::failure(duration.error());
    }
    const auto* canonical = dynamic_cast<const MediaCanonicalAccessUnitBuffer*>(media.get());
    const auto receiveObservation = canonical ? canonical->codecReceiveObservation() : std::nullopt;
    auto scheduled = MediaScheduledAccessUnit::create(
        MediaScheduledAccessUnitParameters{
            std::move(media), MediaScheduledStream::Video,
            presentation.value(), dispatch.value(),
            outputSchedule.value().presentation,
            outputSchedule.value().dispatch,
            outputSchedule.value().emit,
            duration.value(), m_initialGeneration,
            MediaCanonicalAccessUnitSequence(m_nextSequence++), receiveObservation});
    if (scheduled) m_lastDispatch = dispatch.value();
    return scheduled;
}

::media::Result<MediaNodeProcessResult>
MediaVideoOutputSchedulerNode::emitPending(
    MediaGraphExecutionContext& context)
{
    if (m_pendingActivation) {
        MediaBufferRef activation = std::move(m_pendingActivation);
        auto emitted = emitOutput(context, "activation", activation);
        return emitted ? processProgress()
                       : processProgress(std::move(emitted));
    }
    if (!m_pendingScheduled || !m_pendingDeadline) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::internalError(
                "VideoOnly scheduler pending state is incomplete"));
    }
    auto now = m_authority->now();
    if (!now) {
        return ::media::Result<MediaNodeProcessResult>::failure(now.error());
    }
    if (now.value() < *m_pendingDeadline) {
        return ::media::Result<MediaNodeProcessResult>::success(
            {MediaNodeProcessState::Waiting,
             m_authority->deadlineWait(
                 *m_pendingDeadline,
                 MediaNodeDeadlineWakePolicy::InputOrDeadline)});
    }
    MediaBufferRef scheduled = std::move(m_pendingScheduled);
    m_pendingDeadline.reset();
    auto emitted = emitOutput(context, "scheduled_video", scheduled);
    return emitted ? processProgress()
                   : processProgress(std::move(emitted));
}

::media::Result<MediaNodeProcessResult>
MediaVideoOutputSchedulerNode::onProcess(
    MediaGraphExecutionContext& context)
{
    if (!m_configured) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::notInitialized(
                "VideoOnly scheduler has no configured runtime product"));
    }
    if (m_pendingActivation || m_pendingScheduled) return emitPending(context);
    auto input = tryPopInputOptional(context, "video");
    if (!input) {
        return ::media::Result<MediaNodeProcessResult>::failure(input.error());
    }
    if (!input.value()) {
        if (!m_startedMedia) {
            auto deadline = validateStartupDeadline();
            if (!deadline) {
                return ::media::Result<MediaNodeProcessResult>::failure(
                    deadline.error());
            }
            return ::media::Result<MediaNodeProcessResult>::success(
                MediaNodeProcessResult::waitingUntilInputOrDeadline(
                    m_startedAt + std::chrono::nanoseconds(
                        m_maximumStartupWait.nanoseconds())));
        }
        return processWaiting();
    }
    MediaBufferRef buffer = std::move(*input.value());
    if (buffer->isEof() || buffer->isFlush()) {
        if (!m_startedMedia) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::ioFailure(
                    "VideoOnly scheduler reached end before activation"));
        }
        auto emitted = emitOutput(context, "scheduled_video", buffer);
        return buffer->isEof() ? processFinished(emitted)
                               : processProgress(emitted);
    }
    if (!FFmpegPacketView::isPacket(buffer) ||
        buffer->streamKind() != MediaStreamKind::Video ||
        buffer->payloadKind() != MediaPayloadKind::Packet ||
        buffer->pts() == invalidMediaTimeValue ||
        buffer->dts() == invalidMediaTimeValue ||
        !buffer->timeDescriptor().timeBase.isKnown()) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly scheduler requires video packets with explicit PTS/DTS/time base"));
    }
    const auto& timeBase = buffer->timeDescriptor().timeBase;
    if (timeBase.num != m_packetTimeBase.num ||
        timeBase.den != m_packetTimeBase.den) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly scheduler packet time base disagrees with its plan"));
    }
    const auto footprint = buffer->payloadFootprintBytes();
    if (!footprint || *footprint > m_maximumUnitBytes ||
        *footprint > m_byteCapacity) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "VideoOnly scheduler packet exceeds planner byte bounds"));
    }
    if (!m_startedMedia) {
        auto deadline = validateStartupDeadline();
        if (!deadline) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                deadline.error());
        }
        if (m_requireKeyFrame && !buffer->isKeyFrame()) {
            return processProgress();
        }
        auto sourceStart = MediaRunningTime::checkedFromTicks(
            buffer->dts(), timeBase.num, timeBase.den);
        if (!sourceStart) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                sourceStart.error());
        }
        auto activation = m_authority->activate(
            sourceStart.value(), m_activationLead);
        if (!activation) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                activation.error());
        }
        auto facts = m_authority->validateActivation(activation.value());
        if (!facts) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                facts.error());
        }
        m_sourceStart = facts.value().sourceStart;
        m_masterRelease = facts.value().masterRelease;
        m_startedMedia = true;
        m_pendingActivation = std::move(activation).value();
    }
    auto scheduled = schedule(std::move(buffer));
    if (!scheduled) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            scheduled.error());
    }
    const auto* unit = dynamic_cast<const MediaScheduledAccessUnit*>(
        scheduled.value().get());
    if (!unit) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::internalError(
                "VideoOnly scheduler failed to materialize scheduled AU"));
    }
    auto ready = m_authority->now();
    if (!ready) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ready.error());
    }
    recordEncodedReady(*unit, ready.value());
    auto preparationDeadline = MediaOutputSchedule::releaseTime(
        unit->emitOnMaster(), m_protocolPreparationLead);
    if (!preparationDeadline) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            preparationDeadline.error());
    }
    m_pendingDeadline = preparationDeadline.value();
    m_pendingScheduled = std::move(scheduled).value();
    return emitPending(context);
}

::media::Status MediaVideoOutputSchedulerNode::stop(
    MediaGraphExecutionContext& context)
{
    emitDiagnostics("stopped");
    resetState();
    return FFmpegNodeRuntime::stop(context);
}

void MediaVideoOutputSchedulerNode::abort(
    MediaGraphExecutionContext& context) noexcept
{
    emitDiagnostics("aborted");
    if (m_authority) m_authority->markAborted();
    resetState();
    FFmpegNodeRuntime::abort(context);
}

void MediaVideoOutputSchedulerNode::recordEncodedReady(
    const MediaScheduledAccessUnit& unit,
    MediaRunningTime ready) noexcept
{
    // Keep both endpoints of the same interval. Scheduler completion is
    // distinct from encoder completion, especially under graph backpressure.
    const auto* packet = FFmpegPacketView::packetBuffer(unit.media());
    if (packet && packet->encodedAt()) {
        const TimingSample current{
            unit.canonicalSequence().value(), unit.canonicalPresentation(),
            unit.canonicalDispatch(), m_authority->timeAt(*packet->encodedAt()),
            ready, unit.presentationOnMaster()};
        if (m_previousTiming) {
            const auto gap = current.mappedPts.checkedSubtract(m_previousTiming->mappedPts);
            if (gap && gap.value().nanoseconds() > 0 &&
                (!m_longestGap || gap.value().nanoseconds() > m_longestGap->nanoseconds)) {
                m_longestGap = PresentationGap{
                    *m_previousTiming, current, gap.value().nanoseconds()};
            }
        }
        m_previousTiming = current;
    } else {
        m_previousTiming.reset();
    }
    const auto afterEmit = ready.checkedSubtract(unit.emitOnMaster());
    if (!afterEmit ||
        afterEmit.value().nanoseconds() <=
            m_maximumEncodedReadyAfterEmitNanoseconds) {
        return;
    }
    m_maximumEncodedReadyAfterEmitNanoseconds =
        afterEmit.value().nanoseconds();
    m_worstEncodedReadyNanoseconds = ready.nanoseconds();
    m_worstEncodedEmitNanoseconds = unit.emitOnMaster().nanoseconds();
    m_worstEncodedDispatchNanoseconds =
        unit.dispatchOnMaster().nanoseconds();
    if (m_masterRelease) {
        const auto afterMasterRelease = ready.checkedSubtract(*m_masterRelease);
        m_worstEncodedReadyAfterMasterReleaseNanoseconds = afterMasterRelease
            ? afterMasterRelease.value().nanoseconds() : 0;
    }
    if (m_sourceStart) {
        const auto dtsDelta = unit.canonicalDispatch().checkedSubtract(
            *m_sourceStart);
        m_worstEncodedDtsDeltaNanoseconds = dtsDelta
            ? dtsDelta.value().nanoseconds() : 0;
    }
    m_worstEncodedDts = unit.media()->dts();
    m_worstEncodedSequence = unit.canonicalSequence().value();
}

void MediaVideoOutputSchedulerNode::emitDiagnostics(
    const char* stage) noexcept
{
    if (m_diagnosticsEmitted) return;
    m_diagnosticsEmitted = true;
    try {
        std::ostringstream out;
        out << "video_output_scheduler stage=" << stage
            << " activation_lead_ns=" << m_activationLead.nanoseconds()
            << " transport_lead_ns=" << m_transportLead.nanoseconds()
            << " protocol_preparation_lead_ns="
            << m_protocolPreparationLead.nanoseconds()
            << " source_start_ns="
            << (m_sourceStart ? m_sourceStart->nanoseconds() : 0)
            << " master_release_ns="
            << (m_masterRelease ? m_masterRelease->nanoseconds() : 0)
            << " planned_cadence_lookahead_ns=" << m_maximumCadenceLookahead.nanoseconds()
            << " mapped_beyond_lookahead_count=" << m_mappedBeyondLookaheadCount
            << " maximum_mapped_beyond_lookahead_ns=" << m_maximumMappedBeyondLookaheadNs
            << " nominal_beyond_lookahead_count=" << m_nominalBeyondLookaheadCount
            << " maximum_nominal_beyond_lookahead_ns=" << m_maximumNominalBeyondLookaheadNs
            << " maximum_encoded_ready_after_emit_ns="
            << (m_worstEncodedSequence == 0
                    ? 0 : m_maximumEncodedReadyAfterEmitNanoseconds)
            << " worst_ready_ns=" << m_worstEncodedReadyNanoseconds
            << " worst_emit_ns=" << m_worstEncodedEmitNanoseconds
            << " worst_dispatch_ns=" << m_worstEncodedDispatchNanoseconds
            << " worst_ready_after_master_release_ns="
            << m_worstEncodedReadyAfterMasterReleaseNanoseconds
            << " worst_packet_dts_delta_ns="
            << m_worstEncodedDtsDeltaNanoseconds
            << " worst_packet_dts=" << m_worstEncodedDts
            << " worst_source_sequence=" << m_worstEncodedSequence;
        if (m_longestGap) {
            out << " longest_pts_gap_ns=" << m_longestGap->nanoseconds;
            const auto appendSample = [&](const char* prefix, const TimingSample& sample) {
                out << prefix << "sequence=" << sample.sequence
                    << prefix << "packet_pts_ns=" << sample.packetPts.nanoseconds()
                    << prefix << "packet_dts_ns=" << sample.packetDts.nanoseconds()
                    << prefix << "encoded_ns=" << sample.encoded.nanoseconds()
                    << prefix << "scheduled_ns=" << sample.scheduled.nanoseconds()
                    << prefix << "mapped_pts_ns=" << sample.mappedPts.nanoseconds();
            };
            appendSample(" gap_before_", m_longestGap->before);
            appendSample(" gap_after_", m_longestGap->after);
        }
        mediaGraphDiagnosticLog(
            MediaGraphDiagnosticLevel::Summary,
            MediaGraphDiagnosticPhase::RuntimeNode,
            out.str());
    } catch (...) {
    }
}

void MediaVideoOutputSchedulerNode::resetState() noexcept
{
    m_configured = false;
    m_requireKeyFrame = false;
    m_startedMedia = false;
    m_maximumStartupWait = MediaRunningTime::fromNanoseconds(0);
    m_transportLead = MediaRunningTime::fromNanoseconds(0);
    m_protocolPreparationLead = MediaRunningTime::fromNanoseconds(0);
    m_activationLead = MediaRunningTime::fromNanoseconds(0);
    m_mappedBeyondLookaheadCount = 0;
    m_maximumMappedBeyondLookaheadNs = 0;
    m_nominalBeyondLookaheadCount = 0;
    m_maximumNominalBeyondLookaheadNs = 0;
    m_packetCapacity = 0;
    m_maximumUnitBytes = 0;
    m_byteCapacity = 0;
    m_sourceTimeBase = {};
    m_outputFrameRate = {};
    m_packetTimeBase = {};
    m_packetTimingMode.reset();
    m_initialGeneration = 0;
    m_startedAt = {};
    m_pendingDeadline.reset();
    m_pendingActivation.reset();
    m_pendingScheduled.reset();
    m_sourceStart.reset();
    m_masterRelease.reset();
    m_cadenceOffset = MediaRunningTime::fromNanoseconds(0);
    m_lastDispatch.reset();
    m_previousTiming.reset();
    m_longestGap.reset();
    m_nextSequence = 1;
    m_maximumEncodedReadyAfterEmitNanoseconds =
        (std::numeric_limits<std::int64_t>::min)();
    m_worstEncodedReadyNanoseconds = 0;
    m_worstEncodedEmitNanoseconds = 0;
    m_worstEncodedDispatchNanoseconds = 0;
    m_worstEncodedReadyAfterMasterReleaseNanoseconds = 0;
    m_worstEncodedDtsDeltaNanoseconds = 0;
    m_worstEncodedDts = 0;
    m_worstEncodedSequence = 0;
    m_diagnosticsEmitted = false;
}

} // namespace media::ffmpeg::graph
