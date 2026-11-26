#include "internal/graph/planner/realtime/MediaTsEncodedStartupPlan.h"
#include "internal/graph/protocol/mpegts/MediaTsVideoAccessUnitFramer.h"
#include "internal/graph/protocol/mpegts/MediaTsAacAdtsFramer.h"
#include "internal/graph/runtime/buffer/FFmpegPacketBuffer.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"

#include <algorithm>

namespace media::ffmpeg::graph {

::media::Result<MediaRunningTime> MediaTsEncodedStartupPlan::selectTransportLead(
    const MediaCanonicalAccessUnitBuffer& video, MediaRunningTime videoDispatch,
    const MediaCanonicalAccessUnitBuffer& audio, MediaRunningTime audioDispatch) const
{
    using Result = ::media::Result<MediaRunningTime>;
    const auto* v = dynamic_cast<const FFmpegPacketBuffer*>(video.media().get());
    const auto* a = dynamic_cast<const FFmpegPacketBuffer*>(audio.media().get());
    const auto* program = mux.audioVideoProgram();
    if (!program || !v || !a || !v->packet() || !a->packet() ||
        !v->packet()->data || !a->packet()->data || v->packet()->size <= 0 || a->packet()->size <= 0 ||
        v->streamKind() != MediaStreamKind::Video || a->streamKind() != MediaStreamKind::Audio)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS startup service requires two encoded packet payloads matching the A/V program"));
    auto framed = MediaTsVideoAccessUnitFramer::measure(mux, videoConfig,
        {v->packet()->data, static_cast<std::size_t>(v->packet()->size)}, v->isKeyFrame());
    if (!framed) return Result::failure(framed.error());
    auto adts = MediaTsAacAdtsFramer::maximumFramedPayloadBytes(program->aac,
        static_cast<std::size_t>(a->packet()->size));
    if (!adts) return Result::failure(adts.error());
    // PTS alone is the smallest PES header. Extra DTS, discontinuity and reports
    // can increase demand and are checked with the actual clock in the mux.
    auto videoCost = service.minimumServiceForPes(framed.value().totalBytes, false, v->isKeyFrame());
    if (!videoCost) return Result::failure(videoCost.error());
    auto audioCost = service.minimumServiceForPes(adts.value(), false, false);
    if (!audioCost) return Result::failure(audioCost.error());
    auto span = (std::max)(videoDispatch, audioDispatch).checkedSubtract((std::min)(videoDispatch, audioDispatch));
    if (!span) return Result::failure(span.error());
    const auto sharedWindow = [&](MediaRunningTime videoTime, MediaRunningTime audioTime) -> Result {
        const bool videoFirst = videoDispatch <= audioDispatch;
        const auto first = videoFirst ? videoTime : audioTime;
        const auto second = videoFirst ? audioTime : videoTime;
        // Carry only service that remains when the next access unit becomes eligible.
        // Disjoint service intervals need no combined-duration representation.
        const auto idleOrService = (std::min)(span.value(), first);
        auto outstanding = first.checkedSubtract(idleOrService);
        if (!outstanding) return Result::failure(outstanding.error());
        auto accumulated = outstanding.value().checkedAdd(second);
        if (!accumulated) return Result::failure(accumulated.error());
        return Result::success((std::max)(first, accumulated.value()));
    };
    auto minimum = sharedWindow(videoCost.value().mediaDuration, audioCost.value().mediaDuration);
    if (!minimum) return Result::failure(minimum.error());
    const auto admitted = encodedReservationLead;
    if (preparedTransportLead.nanoseconds() <= 0 || preparedTransportLead > mux.transportDecodeLead() || mux.transportDecodeLead() > admitted)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS startup transport estimate is outside its admitted window"));
    if (minimum.value() > admitted)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS startup encoded heads exceed planned transport window minimum_service_ns=" +
            std::to_string(minimum.value().nanoseconds()) + " transport_window_ns=" +
            std::to_string(admitted.nanoseconds())));
    if (preparedTransportLead == admitted) return Result::success(admitted);
    auto videoPaced = service.pacedMediaDuration(videoCost.value().payloadBytes);
    if (!videoPaced) return Result::failure(videoPaced.error());
    auto audioPaced = service.pacedMediaDuration(audioCost.value().payloadBytes);
    if (!audioPaced) return Result::failure(audioPaced.error());
    auto paced = sharedWindow(videoPaced.value(), audioPaced.value());
    if (!paced) return Result::failure(paced.error());
    // The sender increases its nominal pacing rate under queue pressure. The
    // immutable admission bound still applies when nominal service needs longer.
    return Result::success((std::min)(admitted,
        (std::max)({paced.value(), preparedTransportLead, mux.startupEmissionPreroll()})));
}

} // namespace media::ffmpeg::graph
