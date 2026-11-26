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
    const auto videoTime = videoCost.value().mediaDuration;
    const auto audioTime = audioCost.value().mediaDuration;
    auto sum = videoTime.checkedAdd(audioTime);
    if (!sum) return Result::failure(sum.error());
    auto overlap = sum.value().checkedSubtract(span.value());
    if (!overlap) return Result::failure(overlap.error());
    const auto minimum = (std::max)({videoTime, audioTime, overlap.value()});
    const auto admitted = encodedReservationLead;
    if (preparedTransportLead.nanoseconds() <= 0 || preparedTransportLead > mux.transportDecodeLead() || mux.transportDecodeLead() > admitted)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS startup transport estimate is outside its admitted window"));
    if (minimum > admitted)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "TS startup encoded heads exceed planned transport window minimum_service_ns=" +
            std::to_string(minimum.nanoseconds()) + " transport_window_ns=" +
            std::to_string(admitted.nanoseconds())));
    return Result::success((std::max)({minimum, preparedTransportLead, mux.startupEmissionPreroll()}));
}

} // namespace media::ffmpeg::graph
