#include "internal/graph/nodes/sync/MediaCanonicalInputNode.h"

#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/nodes/MediaRequiredNodeOptions.h"
#include "internal/graph/runtime/buffer/FFmpegFrameBuffer.h"
#include "internal/graph/runtime/buffer/FFmpegPacketBuffer.h"
#include "internal/graph/runtime/buffer/MediaVideoDecodeBuffer.h"
#include "internal/graph/runtime/buffer/MediaAvStartupEnvelopeBuffer.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/runtime/channel/MediaRequiredInputReader.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"
#include "internal/graph/sync/MediaCanonicalLineage.h"

extern "C" {
#include <libavutil/mathematics.h>
}

#include "internal/graph/sync/MediaCanonicalAudioSamplesBuffer.h"
#include "internal/graph/sync/MediaCanonicalVideoFrameBuffer.h"

#include <limits>
#include <string>

namespace media::ffmpeg::graph {

MediaCanonicalInputNode::MediaCanonicalInputNode(MediaNodeId nodeId, MediaStartupSharedObjectPlan envelopeStorage)
    : FFmpegNodeRuntime(nodeId, staticKind(), "MediaCanonicalInputNode"),
      m_envelopeStorage(std::move(envelopeStorage)) {}

MediaNodeKind MediaCanonicalInputNode::staticKind() noexcept
{
    return MediaNodeKind::CanonicalInput;
}

::media::Result<MediaOutputCommitReservation>
MediaCanonicalInputNode::reserveOutputCommit(
    const MediaBufferRef& buffer) const
{
    if (!dynamic_cast<const MediaControlBuffer*>(buffer.get())) {
        return FFmpegNodeRuntime::reserveOutputCommit(buffer);
    }
    if (!m_controlGenerationPolicy || !m_syncGroup) {
        return ::media::Result<
            MediaOutputCommitReservation>::failure(
                ::media::ErrorInfo::notInitialized(
                    "Canonical input control policy is not configured"));
    }
    auto classified = classifyMediaAvSyncControl(
        buffer, *m_controlGenerationPolicy, *m_syncGroup,
        m_initialGeneration);
    if (!classified) {
        return ::media::Result<
            MediaOutputCommitReservation>::failure(
                classified.error());
    }
    return reserveMediaAvSyncControlPublication(
        std::move(classified).value(), std::nullopt,
        MediaControlConsumerGenerationRequirement::None);
}

::media::Status MediaCanonicalInputNode::stop(MediaGraphExecutionContext& context)
{
    resetState();
    return FFmpegNodeRuntime::stop(context);
}

void MediaCanonicalInputNode::abort(MediaGraphExecutionContext& context) noexcept
{
    resetState();
    FFmpegNodeRuntime::abort(context);
}

void MediaCanonicalInputNode::resetState() noexcept
{
    m_stream.reset();
    m_decodeOrder.reset();
    m_keyTraceEmitted = false;
    m_sourceIdentity.clear();
    m_generation.reset();
    m_nextSequence = 1;
    m_audioSampleRate = 0;
    m_audioSampleCount = 0;
    m_durationMode.reset();
    m_audioTimeline.reset();
    m_syncGroup.reset();
    m_initialGeneration = 0;
    m_controlGenerationPolicy.reset();
}

::media::Status MediaCanonicalInputNode::configure(
    MediaGraphExecutionContext& context)
{
    if (m_stream) return ::media::Status::success();
    const auto* options = nodeOptions(context);
    auto stream = requiredNodeOption(options, "MediaCanonicalInputNode",
                                     "canonical_input.stream");
    auto identity = requiredNodeOption(options, "MediaCanonicalInputNode",
                                       "canonical_input.source_identity");
    auto durationSource = requiredNodeOption(options, "MediaCanonicalInputNode",
                                             "canonical_input.duration_source");
    auto syncGroup = requiredNodeOption(
        options, "MediaCanonicalInputNode",
        "canonical_input.sync_group");
    auto initialGeneration = requiredPositiveInt64NodeOption(
        options, "MediaCanonicalInputNode",
        "canonical_input.initial_generation");
    auto controlGenerationPolicy = requiredNodeOption(
        options, "MediaCanonicalInputNode",
        "canonical_input.control_generation_policy");
    if (!stream || !identity || !durationSource ||
        !syncGroup || !initialGeneration ||
        !controlGenerationPolicy) {
        if (!stream) return ::media::Status::failure(stream.error());
        if (!identity) return ::media::Status::failure(identity.error());
        if (!durationSource) return ::media::Status::failure(durationSource.error());
        if (!syncGroup) {
            return ::media::Status::failure(syncGroup.error());
        }
        if (!initialGeneration) {
            return ::media::Status::failure(
                initialGeneration.error());
        }
        return ::media::Status::failure(
            controlGenerationPolicy.error());
    }
    MediaScheduledStream configuredStream;
    if (stream.value() == "video") configuredStream = MediaScheduledStream::Video;
    else if (stream.value() == "audio") configuredStream = MediaScheduledStream::Audio;
    else return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
        "Canonical input rejects unknown planned stream"));
    std::optional<MediaDecodeOrderMode> configuredOrder;
    if (durationSource.value() == "access_unit_point") {
        if (configuredStream != MediaScheduledStream::Video || options->has("canonical_input.decode_order"))
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Video AU points cannot declare a canonical decode order"));
    } else {
        auto order = requiredNodeOption(options, "MediaCanonicalInputNode", "canonical_input.decode_order");
        if (!order) return ::media::Status::failure(order.error());
        if (order.value() == "reordered")
            configuredOrder = MediaDecodeOrderMode::ReorderedRequiresDecodeTime;
        else if (order.value() == "presentation")
            configuredOrder = MediaDecodeOrderMode::PresentationOrderNoReorder;
        else return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Canonical input rejects unknown planned decode order"));
    }
    std::uint32_t configuredSampleCount = 0;
    std::optional<DurationMode> configuredDurationMode;
    if (durationSource.value() == "access_unit_point") {
        configuredDurationMode = DurationMode::AccessUnitPoint;
    } else if (durationSource.value() == "capture_frame") {
        if (configuredOrder != MediaDecodeOrderMode::PresentationOrderNoReorder)
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Capture frames require presentation order"));
        configuredDurationMode = DurationMode::CaptureFrame;
    } else if (configuredStream == MediaScheduledStream::Video) {
        if (durationSource.value() == "mapped_source_timing") {
            configuredDurationMode = DurationMode::MappedSourceTiming;
        } else if (durationSource.value() == "raw_packet_time_base") {
            configuredDurationMode = DurationMode::RawPacketTimeBase;
        } else {
            return ::media::Status::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical video input requires an explicit duration mode"));
        }
    } else {
        if (durationSource.value() == "mapped_source_timing") {
            configuredDurationMode = DurationMode::MappedSourceTiming;
        } else if (durationSource.value() == "raw_packet_time_base") {
            configuredDurationMode = DurationMode::RawPacketTimeBase;
        } else if (durationSource.value() == "planned_audio_samples") {
            configuredDurationMode = DurationMode::PlannedAudioSamples;
            auto sampleCount = requiredPositiveIntNodeOption(
                options, "MediaCanonicalInputNode",
                "canonical_input.audio_sample_count");
            if (!sampleCount) {
                return ::media::Status::failure(sampleCount.error());
            }
            configuredSampleCount =
                static_cast<std::uint32_t>(sampleCount.value());
        } else {
            return ::media::Status::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical audio input requires an explicit duration mode"));
        }
    }
    int configuredSampleRate = 0;
    std::optional<MediaCanonicalAudioSourceTimeline> configuredAudioTimeline;
    if (configuredStream == MediaScheduledStream::Audio) {
        auto sampleRate = requiredPositiveIntNodeOption(
            options, "MediaCanonicalInputNode", "canonical_input.audio_sample_rate");
        if (!sampleRate) return ::media::Status::failure(sampleRate.error());
        configuredSampleRate = sampleRate.value();
        auto timeline =
            MediaCanonicalAudioSourceTimeline::create(configuredSampleRate);
        if (!timeline) return ::media::Status::failure(timeline.error());
        configuredAudioTimeline.emplace(std::move(timeline).value());
    }
    auto configuredSyncGroup = context.findAvSyncGroup(
        MediaAvSyncGroupKey(std::move(syncGroup).value()));
    if (!configuredSyncGroup) {
        return ::media::Status::failure(
            ::media::ErrorInfo::notInitialized(
                "Canonical input requires registered sync group"));
    }
    const auto configuredInitialGeneration =
        static_cast<std::uint64_t>(
            initialGeneration.value());
    auto decodedControlGenerationPolicy =
        decodeMediaControlGenerationPolicy(
            controlGenerationPolicy.value());
    if (!decodedControlGenerationPolicy) {
        return ::media::Status::failure(
            decodedControlGenerationPolicy.error());
    }
    m_stream.emplace(configuredStream);
    m_decodeOrder = configuredOrder;
    m_sourceIdentity = std::move(identity).value();
    m_audioSampleRate = configuredSampleRate;
    m_audioSampleCount = configuredSampleCount;
    m_durationMode = configuredDurationMode;
    m_audioTimeline = std::move(configuredAudioTimeline);
    m_syncGroup = std::move(configuredSyncGroup);
    m_initialGeneration = configuredInitialGeneration;
    m_controlGenerationPolicy =
        decodedControlGenerationPolicy.value();
    return ::media::Status::success();
}

::media::Result<MediaRunningTime> MediaCanonicalInputNode::durationFor(
    const MediaBufferRef& buffer) const
{
    if (!m_durationMode) {
        return ::media::Result<MediaRunningTime>::failure(
            ::media::ErrorInfo::notInitialized(
                "Canonical duration mode is not configured"));
    }
    if (*m_durationMode == DurationMode::PlannedAudioSamples) {
        const auto whole = m_audioSampleCount / static_cast<std::uint32_t>(m_audioSampleRate);
        const auto remainder = m_audioSampleCount % static_cast<std::uint32_t>(m_audioSampleRate);
        if (whole > static_cast<std::uint64_t>(
                        std::numeric_limits<std::int64_t>::max() / 1'000'000'000LL)) {
            return ::media::Result<MediaRunningTime>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical audio sample duration overflows nanoseconds"));
        }
        const std::int64_t duration =
            static_cast<std::int64_t>(whole) * 1'000'000'000LL +
            (static_cast<std::int64_t>(remainder) * 1'000'000'000LL +
             m_audioSampleRate / 2) / m_audioSampleRate;
        if (duration <= 0) {
            return ::media::Result<MediaRunningTime>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical audio sample duration is not positive"));
        }
        return ::media::Result<MediaRunningTime>::success(
            MediaRunningTime::fromNanoseconds(duration));
    }
    const auto* packet =
        dynamic_cast<const FFmpegPacketBuffer*>(buffer.get());
    if (*m_durationMode == DurationMode::MappedSourceTiming) {
        if (!packet || !packet->sourceTiming() ||
            !packet->sourceTiming()->durationNs ||
            *packet->sourceTiming()->durationNs <= 0) {
            return ::media::Result<MediaRunningTime>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical mapped-duration mode requires positive mapped evidence"));
        }
        return ::media::Result<MediaRunningTime>::success(
            MediaRunningTime::fromNanoseconds(
                *packet->sourceTiming()->durationNs));
    }
    const auto* frame = dynamic_cast<const FFmpegFrameBuffer*>(buffer.get());
    const auto ticks = *m_durationMode == DurationMode::CaptureFrame
        ? (frame && frame->frame() ? frame->frame()->duration : 0)
        : (packet && packet->packet() ? packet->packet()->duration : 0);
    if (ticks <= 0) {
        return ::media::Result<MediaRunningTime>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Canonical media duration requires positive runtime evidence"));
    }
    const MediaTimeDescriptor& time = buffer->timeDescriptor();
    if (!time.hasKnownTimeBase()) {
        return ::media::Result<MediaRunningTime>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Canonical packet duration requires runtime time base"));
    }
    const AVRational timeBase{time.timeBase.num, time.timeBase.den};
    const auto nanoseconds = av_rescale_q_rnd(
        ticks, timeBase, AVRational{1, 1'000'000'000},
        static_cast<AVRounding>(AV_ROUND_NEAR_INF | AV_ROUND_PASS_MINMAX));
    if (nanoseconds <= 0) {
        return ::media::Result<MediaRunningTime>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Canonical packet duration is not representable"));
    }
    return ::media::Result<MediaRunningTime>::success(
        MediaRunningTime::fromNanoseconds(nanoseconds));
}

::media::Result<std::uint32_t>
MediaCanonicalInputNode::audioSampleCountFor(
    const MediaBufferRef& buffer) const
{
    if (!m_durationMode) {
        return ::media::Result<std::uint32_t>::failure(
            ::media::ErrorInfo::notInitialized(
                "Canonical audio duration mode is not configured"));
    }
    if (*m_durationMode == DurationMode::PlannedAudioSamples) {
        return m_audioSampleCount > 0
            ? ::media::Result<std::uint32_t>::success(m_audioSampleCount)
            : ::media::Result<std::uint32_t>::failure(
                  ::media::ErrorInfo::notInitialized(
                      "Canonical audio sample count is not configured"));
    }
    const auto* packet =
        dynamic_cast<const FFmpegPacketBuffer*>(buffer.get());
    if (m_audioSampleRate <= 0) {
        return ::media::Result<std::uint32_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Canonical audio sample projection requires its planned sample rate"));
    }
    if (*m_durationMode == DurationMode::CaptureFrame) {
        const auto* frame = dynamic_cast<const FFmpegFrameBuffer*>(buffer.get());
        if (!frame || !frame->frame() || frame->frame()->sample_rate != m_audioSampleRate ||
            frame->frame()->nb_samples <= 0)
            return ::media::Result<std::uint32_t>::failure(::media::ErrorInfo::invalidArgument(
                "Capture PCM frame disagrees with the prepared audio format"));
        return ::media::Result<std::uint32_t>::success(static_cast<std::uint32_t>(frame->frame()->nb_samples));
    }
    std::int64_t samples = 0;
    if (*m_durationMode == DurationMode::MappedSourceTiming) {
        if (!packet || !packet->sourceTiming() ||
            !packet->sourceTiming()->durationNs ||
            *packet->sourceTiming()->durationNs <= 0) {
            return ::media::Result<std::uint32_t>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical mapped-duration audio requires mapped sample evidence"));
        }
        samples = av_rescale_q_rnd(
            *packet->sourceTiming()->durationNs,
            AVRational{1, 1'000'000'000},
            AVRational{1, m_audioSampleRate},
            static_cast<AVRounding>(
                AV_ROUND_NEAR_INF | AV_ROUND_PASS_MINMAX));
    } else {
        const MediaTimeDescriptor& time = buffer->timeDescriptor();
        if (!packet || !packet->packet() ||
            packet->packet()->duration <= 0 ||
            !time.hasKnownTimeBase()) {
            return ::media::Result<std::uint32_t>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical raw packet-duration audio requires packet timing"));
        }
        samples = av_rescale_q_rnd(
            packet->packet()->duration,
            AVRational{time.timeBase.num, time.timeBase.den},
            AVRational{1, m_audioSampleRate},
            static_cast<AVRounding>(
                AV_ROUND_NEAR_INF | AV_ROUND_PASS_MINMAX));
    }
    if (samples <= 0 ||
        samples > std::numeric_limits<std::uint32_t>::max()) {
        return ::media::Result<std::uint32_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Canonical packet-duration audio sample projection is not representable"));
    }
    return ::media::Result<std::uint32_t>::success(
        static_cast<std::uint32_t>(samples));
}

::media::Result<MediaNodeProcessResult> MediaCanonicalInputNode::onProcess(
    MediaGraphExecutionContext& context)
{
    if (auto configured = configure(context); !configured)
        return processProgress(configured);
    auto input = tryReadRequiredInput(
        context.findInputChannel(nodeId(), "in"),
        "Canonical input", "in");
    if (!input) return ::media::Result<MediaNodeProcessResult>::failure(input.error());
    if (!input.value()) return processWaiting();
    if (dynamic_cast<const MediaControlBuffer*>(
            input.value()->get())) {
        auto classified = classifyMediaAvSyncControl(
            *input.value(), *m_controlGenerationPolicy,
            *m_syncGroup, m_initialGeneration);
        if (!classified) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                classified.error());
        }
        switch (classified.value().generation) {
        case MediaControlGenerationDisposition::DropOld:
            return processProgress();
        case MediaControlGenerationDisposition::Withhold:
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical input received control before generation activation"));
        case MediaControlGenerationDisposition::Forward:
            break;
        }
        classified.value().publicationAuthority.reset();
        auto terminal = broadcastControlToAllOutputs(context, *input.value());
        return classified.value().control.flow ==
                MediaControlBufferFlow::Terminal
            ? processFinished(std::move(terminal))
            : processProgress(std::move(terminal));
    }
    const auto* coded = dynamic_cast<const MediaVideoDecodeBuffer*>(input.value()->get());
    if ((m_durationMode == DurationMode::AccessUnitPoint) != (coded != nullptr))
        return ::media::Result<MediaNodeProcessResult>::failure(::media::ErrorInfo::invalidArgument(
            "Canonical input AU wrapper differs from planned timing"));
    const auto* packet = dynamic_cast<const FFmpegPacketBuffer*>(
        coded ? coded->media().get() : input.value()->get());
    const auto* frame = dynamic_cast<const FFmpegFrameBuffer*>(input.value()->get());
    const auto* evidence = m_durationMode == DurationMode::CaptureFrame
        ? (frame && frame->captureTiming() ? &*frame->captureTiming() : nullptr)
        : (packet && packet->sourceTiming() ? &*packet->sourceTiming() : nullptr);
    if (!evidence)
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Canonical input requires validated packet source timing"));
    const auto& timing = *evidence;
    if (timing.readiness != MediaSourceClockReadiness::Locked ||
        timing.generation == 0 || !timing.presentationNs)
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Canonical input requires locked nonzero-generation clock evidence with presentation time"));
    if (m_generation && timing.generation < *m_generation) {
        return processProgress();
    }
    if (m_generation && timing.generation > *m_generation) {
        if (*m_generation == std::numeric_limits<std::uint64_t>::max() ||
            timing.generation != *m_generation + 1) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "Canonical input rejects a skipped generation"));
        }
        m_nextSequence = 1;
        if (m_audioTimeline) m_audioTimeline->reset();
    }
    m_generation = timing.generation;
    if (coded) {
        const auto& au = coded->lineage();
        if (!au || au->identity.sourceIdentity.view() != m_sourceIdentity)
            return ::media::Result<MediaNodeProcessResult>::failure(::media::ErrorInfo::invalidArgument(
                "Startup AU requires its planned source identity"));
        return publishStartupUnit(context, *input.value(), MediaAvStartupAccessUnit{
            MediaAvStartupStream::Video, au->identity.sourceIdentity, au->identity.sourceSequence.value(),
            0, au->presentation, au->point, timing.readiness, timing.generation,
            coded->isKeyFrame(), std::nullopt});
    }
    auto duration = durationFor(*input.value());
    if (!duration) {
        return ::media::Result<MediaNodeProcessResult>::failure(duration.error());
    }
    const auto sequence = MediaSourceAccessUnitSequence(m_nextSequence);
    std::optional<MediaCanonicalAudioSampleInterval> audioInterval;
    std::uint32_t audioSampleCount = 0;
    if (*m_stream == MediaScheduledStream::Audio) {
        if (!m_audioTimeline) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::internalError(
                    "Canonical audio input timeline is not configured"));
        }
        auto sampleCount = audioSampleCountFor(*input.value());
        if (!sampleCount) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                sampleCount.error());
        }
        audioSampleCount = sampleCount.value();
        auto appended = m_audioTimeline->append(
            MediaRunningTime::fromNanoseconds(*timing.presentationNs),
            audioSampleCount, timing.generation, m_nextSequence);
        if (!appended) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                appended.error());
        }
        audioInterval = std::move(appended).value();
    }
    const std::optional<std::int64_t> audioFirstSample =
        audioInterval
        ? std::optional<std::int64_t>(audioInterval->begin)
        : std::nullopt;
    const auto& media = *input.value();
    const auto expected = *m_stream == MediaScheduledStream::Video ? MediaStreamKind::Video : MediaStreamKind::Audio;
    if (media->streamKind() != expected)
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument("Canonical input stream differs from the planned member"));
    auto mapped = createMediaCanonicalLineage(
        MediaRunningTime::fromNanoseconds(*timing.presentationNs),
        timing.decodeNs ? std::optional{MediaRunningTime::fromNanoseconds(*timing.decodeNs)} : std::nullopt,
        duration.value(), *m_decodeOrder, m_sourceIdentity, sequence, MediaTimeMappingConfidence::Locked,
        timing.generation, m_envelopeStorage.allocation());
    if (!mapped) return ::media::Result<MediaNodeProcessResult>::failure(mapped.error());
    const auto& lineage = mapped.value();
    const auto* source = lineage
        ? std::get_if<MediaSourceAccessUnitIdentity>(&lineage->identity) : nullptr;
    if (!source || source->sourceIdentity.view() != m_sourceIdentity) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Canonical startup requires the original source identity"));
    }
    MediaAvStartupAccessUnit unit{
        *m_stream == MediaScheduledStream::Video ? MediaAvStartupStream::Video
                                                 : MediaAvStartupStream::Audio,
        source->sourceIdentity, m_nextSequence, 0, lineage->presentation,
        duration.value(), MediaSourceClockReadiness::Locked,
        timing.generation,
        *m_stream == MediaScheduledStream::Video &&
            media->isKeyFrame(),
        *m_stream == MediaScheduledStream::Audio
            ? std::optional<MediaAvAudioSampleSpan>(
                  MediaAvAudioSampleSpan{*audioFirstSample,
                                         static_cast<std::uint32_t>(m_audioSampleRate),
                                         audioSampleCount})
            : std::nullopt};
    auto startupMedia = [&]() -> ::media::Result<MediaBufferRef> {
        if (m_durationMode != DurationMode::CaptureFrame)
            return MediaCanonicalAccessUnitBuffer::create(m_envelopeStorage.allocation(), media, lineage,
                std::move(audioInterval), {}, std::nullopt, std::nullopt);
        if (*m_stream == MediaScheduledStream::Video)
            return MediaCanonicalVideoFrameBuffer::create(media, lineage, std::nullopt);
        return MediaCanonicalAudioSamplesBuffer::create(media, lineage, *audioInterval);
    }();
    if (!startupMedia) return ::media::Result<MediaNodeProcessResult>::failure(startupMedia.error());
    return publishStartupUnit(context, std::move(startupMedia).value(), std::move(unit));
}

::media::Result<MediaNodeProcessResult> MediaCanonicalInputNode::publishStartupUnit(
    MediaGraphExecutionContext& context, MediaBufferRef media, MediaAvStartupAccessUnit unit)
{
    if (*m_stream == MediaScheduledStream::Video && unit.keyFrame &&
        !m_keyTraceEmitted) {
        m_keyTraceEmitted = true;
        mediaGraphDiagnosticLog(
            MediaGraphDiagnosticLevel::State,
            MediaGraphDiagnosticPhase::RuntimeNode,
            std::string("rtp_key_trace stage=canonical_input media=") +
                (media->isKeyFrame() ? "1" : "0") +
                " startup_unit=" + (unit.keyFrame ? "1" : "0"));
    }
    if (!m_syncGroup || !m_syncGroup->clock()) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::notInitialized(
                "Canonical input requires the planned sync-group master clock"));
    }
    auto observedAt = m_syncGroup->clock()->now();
    if (!observedAt) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            observedAt.error());
    }
    auto envelope = MediaAvStartupEnvelopeBuffer::create(
        m_envelopeStorage, std::move(media), std::move(unit), observedAt.value());
    if (!envelope)
        return ::media::Result<MediaNodeProcessResult>::failure(envelope.error());
    if (m_durationMode != DurationMode::AccessUnitPoint) ++m_nextSequence;
    auto emitted = emitOutput(context, "out", envelope.value());
    return processProgress(emitted);
}

} // namespace media::ffmpeg::graph
