#include "internal/graph/protocol/mpegts/MediaTsPreflightDurationProbe.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include <string>
#include <type_traits>
#include <utility>

namespace media::ffmpeg::graph {

::media::Result<MediaTsDurationProbeBudget> MediaTsDurationProbeBudget::create(
    std::size_t selectedPacketLimit,
    std::size_t sourcePacketLimit)
{
    if (selectedPacketLimit == 0 || sourcePacketLimit < selectedPacketLimit) {
        return ::media::Result<MediaTsDurationProbeBudget>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MPEG-TS duration probe source limit must cover a positive selected packet limit"));
    }
    return ::media::Result<MediaTsDurationProbeBudget>::success(
        MediaTsDurationProbeBudget{selectedPacketLimit, sourcePacketLimit});
}

::media::Result<MediaTsPreflightDurationProbe>
MediaTsPreflightDurationProbe::create(
    MediaTsRuntimeBinding binding,
    MediaTsDurationProbeBudget budget)
{
    const std::size_t capacity = std::visit(
        [](const auto& selected) {
            using Binding = std::decay_t<decltype(selected)>;
            if constexpr (std::is_same_v<
                              Binding,
                              MediaTsVideoOnlyRuntimeBinding>) {
                return selected.videoPesProvenanceCapacity;
            } else {
                return selected.pesProvenanceCapacity;
            }
        },
        binding);
    if (!MediaTsRuntimeBindingCodec::validate(binding, capacity)) {
        return ::media::Result<MediaTsPreflightDurationProbe>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MPEG-TS duration probe requires a complete typed binding"));
    }
    return ::media::Result<MediaTsPreflightDurationProbe>::success(
        MediaTsPreflightDurationProbe(
            std::move(binding), budget));
}

MediaTsPreflightDurationProbe::MediaTsPreflightDurationProbe(
    MediaTsRuntimeBinding binding,
    MediaTsDurationProbeBudget budget) noexcept
    : m_binding(std::move(binding)),
      m_selectedPacketLimit(budget.selectedPacketLimit()),
      m_sourcePacketLimit(budget.sourcePacketLimit())
{
}

::media::Result<std::optional<MediaTsSelectedPacketDurationEvidence>>
MediaTsPreflightDurationProbe::buffer(MediaTsReadFrameEnvelope envelope,
    MediaTsVideoPacketProbe* videoProbe, std::uint64_t replayPayloadLimit)
{
    const bool audioVideo = std::holds_alternative<
        MediaTsAudioVideoRuntimeBinding>(m_binding);
    if (m_complete || (videoProbe && audioVideo)) {
        return ::media::Result<
            std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "MPEG-TS probe already complete or video probe requested for A/V input"));
    }
    if (envelope.state == MediaTsReadFrameState::Discarded) {
        ++m_sourcePacketCount;
        if (m_sourcePacketCount >= m_sourcePacketLimit) {
            return ::media::Result<
                std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                    ::media::ErrorInfo::notInitialized(
                        "MPEG-TS duration probe source packet limit reached before preflight completed"));
        }
        return ::media::Result<
            std::optional<MediaTsSelectedPacketDurationEvidence>>::success(
                std::nullopt);
    }
    if (envelope.state != MediaTsReadFrameState::Frame || !envelope.packet) {
        return ::media::Result<
            std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                ::media::ErrorInfo::notInitialized(
                    "MPEG-TS duration probe ended before every selected stream published packet duration"));
    }

    const auto video = std::visit(
        [](const auto& selected) { return selected.video; }, m_binding);
    const auto audio = std::get_if<MediaTsAudioVideoRuntimeBinding>(&m_binding);
    const int streamIndex = envelope.packet->stream_index;
    const std::int64_t duration = envelope.packet->duration;
    ++m_sourcePacketCount;
    ++m_selectedPacketCount;
    const bool retain = !videoProbe || videoProbe->retainForReplay(*envelope.packet);
    if (videoProbe) {
        if (streamIndex != video.streamIndex)
            return ::media::Result<std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                ::media::ErrorInfo::invalidArgument("Unexpected MPEG-TS display probe stream"));
        if (envelope.packet->size <= 0 || m_replayPayloadBytes > replayPayloadLimit ||
            static_cast<std::uint64_t>(envelope.packet->size) > replayPayloadLimit - m_replayPayloadBytes)
            return ::media::Result<std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                ::media::ErrorInfo::invalidArgument("MPEG-TS video probe replay payload exceeds admission"));
        if (retain)
            m_replayPayloadBytes += static_cast<std::uint64_t>(envelope.packet->size);
    }
    if (retain)
        m_replay.push_back(std::move(envelope));
    if (streamIndex == video.streamIndex && !m_videoEvidence) {
        if (duration <= 0) {
            return ::media::Result<
                std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "selected MPEG-TS video packet duration must be positive"));
        }
        if (retain) {
            m_videoEvidence = MediaTsPacketDurationEvidence{
                video.streamIndex, video.pid, duration, video.timeBase};
        }
    } else if (audio && streamIndex == audio->audio.streamIndex &&
               !m_audioEvidence) {
        if (duration <= 0) {
            return ::media::Result<
                std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "selected MPEG-TS audio packet duration must be positive"));
        }
        m_audioEvidence = MediaTsPacketDurationEvidence{
            audio->audio.streamIndex, audio->audio.pid, duration,
            audio->audio.timeBase};
    }

    bool videoReady = !videoProbe;
    if (videoProbe && retain && m_videoEvidence) {
        auto ready = videoProbe->observe(*m_replay.back().packet, *m_videoEvidence);
        if (!ready)
            return ::media::Result<std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(ready.error());
        videoReady = ready.value();
    }
    if (m_videoEvidence && !audioVideo && videoReady) {
        if (videoProbe) {
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                "ts_video_probe replay_packets=" + std::to_string(m_replay.size()) +
                " payload_bytes=" + std::to_string(m_replayPayloadBytes) +
                " first_pts=" + std::to_string(m_replay.front().packet->pts) +
                " before_first_key=" + std::to_string(m_selectedPacketCount - m_replay.size()) +
                " last_pts=" + std::to_string(m_replay.back().packet->pts));
        }
        m_complete = true;
        return ::media::Result<
            std::optional<MediaTsSelectedPacketDurationEvidence>>::success(
                MediaTsVideoOnlyPacketDurationEvidence{*m_videoEvidence});
    }
    if (m_videoEvidence && m_audioEvidence) {
        m_complete = true;
        return ::media::Result<
            std::optional<MediaTsSelectedPacketDurationEvidence>>::success(
                MediaTsAudioVideoPacketDurationEvidence{
                    *m_videoEvidence, *m_audioEvidence});
    }
    if (m_selectedPacketCount >= m_selectedPacketLimit) {
        const std::string missing = m_videoEvidence && audioVideo
            ? "audio"
            : videoProbe && m_videoEvidence ? "decoded video frame" : "video";
        return ::media::Result<
            std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                ::media::ErrorInfo::notInitialized(
                    "MPEG-TS duration probe selected packet limit reached without " +
                    missing + " packet duration evidence"));
    }
    if (m_sourcePacketCount >= m_sourcePacketLimit) {
        return ::media::Result<
            std::optional<MediaTsSelectedPacketDurationEvidence>>::failure(
                ::media::ErrorInfo::notInitialized(
                    "MPEG-TS duration probe source packet limit reached before selected evidence completed"));
    }
    return ::media::Result<
        std::optional<MediaTsSelectedPacketDurationEvidence>>::success(
            std::nullopt);
}

::media::Result<MediaTsReadFrameEnvelope>
MediaTsPreflightDurationProbe::popReplay()
{
    if (m_replay.empty()) {
        return ::media::Result<MediaTsReadFrameEnvelope>::failure(
            ::media::ErrorInfo::notInitialized(
                "MPEG-TS preflight replay is exhausted"));
    }
    auto envelope = std::move(m_replay.front());
    m_replay.pop_front();
    return ::media::Result<MediaTsReadFrameEnvelope>::success(
        std::move(envelope));
}

} // namespace media::ffmpeg::graph
