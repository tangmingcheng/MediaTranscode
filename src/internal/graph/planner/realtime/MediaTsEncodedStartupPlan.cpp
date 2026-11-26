#include "internal/graph/planner/realtime/MediaTsEncodedStartupPlan.h"
#include "internal/graph/protocol/mpegts/MediaTsVideoAccessUnitFramer.h"
#include "internal/graph/protocol/mpegts/MediaTsAacAdtsFramer.h"
#include "internal/graph/runtime/buffer/FFmpegPacketBuffer.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include <algorithm>
#include <sstream>

namespace media::ffmpeg::graph {

::media::Result<MediaRunningTime> MediaTsEncodedStartupPlan::selectTransportLead(
    MediaTsStartupPrefix& prefix) const
{
    using Result = ::media::Result<MediaRunningTime>;
    const auto* program = mux.audioVideoProgram();
    if (!program)
        return Result::failure(::media::ErrorInfo::invalidArgument("TS startup requires an encoded A/V prefix"));
    std::optional<std::uint64_t> generation;
    struct TrackPrefix {
        std::size_t count = 0;
        std::uint64_t firstSequence = 0, lastSequence = 0;
        void observe(std::uint64_t sequence) noexcept {
            if (!count) firstSequence = sequence;
            lastSequence = sequence;
            ++count;
        }
    };
    TrackPrefix videoPrefix, audioPrefix;
    struct ServiceWindow {
        MediaRunningTime outstanding = MediaRunningTime::fromNanoseconds(0);
        MediaRunningTime maximum = MediaRunningTime::fromNanoseconds(0);

        ::media::Status add(MediaRunningTime elapsed, MediaRunningTime serviceTime)
        {
            auto remaining = outstanding.checkedSubtract((std::min)(outstanding, elapsed));
            if (!remaining) return ::media::Status::failure(remaining.error());
            auto next = remaining.value().checkedAdd(serviceTime);
            if (!next) return ::media::Status::failure(next.error());
            outstanding = next.value();
            maximum = (std::max)(maximum, outstanding);
            return ::media::Status::success();
        }
    };
    ServiceWindow minimum, paced;
    std::optional<MediaRunningTime> previous;
    for (;;) {
        auto next = prefix.next();
        if (!next) return Result::failure(next.error());
        const auto* unit = next.value();
        if (!unit) break;
        if (!generation) generation = unit->generation();
        if (unit->generation() != *generation)
            return Result::failure(::media::ErrorInfo::invalidArgument("TS startup prefix crosses a generation"));
        const auto* buffer = dynamic_cast<const FFmpegPacketBuffer*>(unit->media().get());
        if (!buffer || !buffer->packet() || !buffer->packet()->data || buffer->packet()->size <= 0)
            return Result::failure(::media::ErrorInfo::invalidArgument("TS startup requires encoded packet payloads"));
        auto dispatch = unit->canonicalDispatch();
        if (!dispatch) return Result::failure(dispatch.error());
        if (previous && dispatch.value() < *previous)
            return Result::failure(::media::ErrorInfo::invalidArgument("TS startup prefix is out of dispatch order"));
        auto elapsed = dispatch.value().checkedSubtract(previous.value_or(dispatch.value()));
        if (!elapsed) return Result::failure(elapsed.error());
        previous = dispatch.value();
        const auto bytes = static_cast<std::size_t>(buffer->packet()->size);
        std::size_t framedBytes;
        const bool video = unit->stream() == MediaScheduledStream::Video;
        if (video && buffer->streamKind() == MediaStreamKind::Video) {
            auto framed = MediaTsVideoAccessUnitFramer::measure(mux, videoConfig,
                {buffer->packet()->data, bytes}, buffer->isKeyFrame());
            if (!framed) return Result::failure(framed.error());
            framedBytes = framed.value().totalBytes;
            videoPrefix.observe(unit->canonicalSequence().value());
        } else if (unit->stream() == MediaScheduledStream::Audio && buffer->streamKind() == MediaStreamKind::Audio) {
            auto framed = MediaTsAacAdtsFramer::maximumFramedPayloadBytes(program->aac, bytes);
            if (!framed) return Result::failure(framed.error());
            framedBytes = framed.value();
            audioPrefix.observe(unit->canonicalSequence().value());
        } else {
            return Result::failure(::media::ErrorInfo::invalidArgument("TS startup packet disagrees with its stream"));
        }
        auto cost = service.minimumServiceForPes(framedBytes, false, video && buffer->isKeyFrame());
        if (!cost) return Result::failure(cost.error());
        auto added = minimum.add(elapsed.value(), cost.value().mediaDuration);
        if (!added) return Result::failure(added.error());
        if (preparedTransportLead != encodedReservationLead) {
            auto duration = service.mediaDurationAtRate(cost.value().payloadBytes, demandWireBytesPerSecond);
            if (!duration) return Result::failure(duration.error());
            // This AU may use any release within the admitted transport window.
            // Reuse the mux's RTCP interval bound before its actual releases are known.
            auto range = service.durationForReleaseRange(cost.value().payloadBytes, cost.value().datagrams,
                MediaRunningTime::fromNanoseconds(0), encodedReservationLead);
            if (!range) return Result::failure(range.error());
            auto withReports = duration.value().checkedAdd(range.value().reportAllowance);
            if (!withReports) return Result::failure(withReports.error());
            added = paced.add(elapsed.value(), withReports.value());
            if (!added) return Result::failure(added.error());
        }
    }
    if (!videoPrefix.count || !audioPrefix.count)
        return Result::failure(::media::ErrorInfo::invalidArgument("TS startup prefix requires both audio and video"));
    const auto admitted = encodedReservationLead;
    if (preparedTransportLead.nanoseconds() <= 0 || preparedTransportLead > mux.transportDecodeLead() || mux.transportDecodeLead() > admitted)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS startup transport estimate is outside its admitted window"));
    if (minimum.maximum > admitted)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS startup encoded heads exceed planned transport window minimum_service_ns=" +
            std::to_string(minimum.maximum.nanoseconds()) + " transport_window_ns=" +
            std::to_string(admitted.nanoseconds())));
    // Budget the observed burst at the admitted demand rate. The sender can
    // use the provisioned peak while retaining the original wire deadlines.
    const auto selected = (std::min)(admitted,
        (std::max)({paced.maximum, preparedTransportLead, mux.startupEmissionPreroll()}));
    if (mediaGraphDiagnosticLevelEnabled(MediaGraphDiagnosticLevel::State)) {
        try {
            std::ostringstream out;
            out << "ts_startup_prefix generation=" << *generation
                << " video_count=" << videoPrefix.count << " video_first=" << videoPrefix.firstSequence
                << " video_last=" << videoPrefix.lastSequence << " audio_count=" << audioPrefix.count
                << " audio_first=" << audioPrefix.firstSequence << " audio_last=" << audioPrefix.lastSequence
                << " minimum_ns=" << minimum.maximum.nanoseconds();
            if (preparedTransportLead != admitted)
                out << " demand_rate_Bps=" << demandWireBytesPerSecond << " paced_ns=" << paced.maximum.nanoseconds();
            out
                << " prepared_ns=" << preparedTransportLead.nanoseconds() << " admitted_ns=" << admitted.nanoseconds()
                << " preroll_ns=" << mux.startupEmissionPreroll().nanoseconds() << " selected_ns=" << selected.nanoseconds();
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::PlannerSelect, out.str());
        } catch (...) {
            // Diagnostic formatting cannot change the activation decision.
        }
    }
    return Result::success(selected);
}

} // namespace media::ffmpeg::graph
