#include "internal/graph/planner/realtime/MediaRealtimeProtocolOutputPlan.h"

#include <utility>

namespace media::ffmpeg::graph {

::media::Result<MediaProjectMpegTsRuntimeOutputPlan>
cloneMediaProjectMpegTsRuntimeOutputPlan(
    const MediaProjectMpegTsRuntimeOutputPlan& source)
{
    if (const auto* udp =
            std::get_if<MediaMpegTsUdpOutputPlan>(&source.transport)) {
        return ::media::Result<
            MediaProjectMpegTsRuntimeOutputPlan>::success(
            MediaProjectMpegTsRuntimeOutputPlan{
                source.protocol,
                source.muxSessionKind,
                source.emission,
                source.seriesBounds,
                source.scheduledBatchMaximumBytes,
                std::variant<MediaMpegTsUdpOutputPlan,
                             MediaMpegTsRtpOutputPlan>(
                    std::in_place_type<MediaMpegTsUdpOutputPlan>,
                    *udp)});
    }
    const auto* rtp =
        std::get_if<MediaMpegTsRtpOutputPlan>(&source.transport);
    if (!rtp) {
        return ::media::Result<
            MediaProjectMpegTsRuntimeOutputPlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Project MPEG-TS runtime output has an unknown transport variant"));
    }
    auto clonedRtp = rtp->clone();
    if (!clonedRtp) {
        return ::media::Result<
            MediaProjectMpegTsRuntimeOutputPlan>::failure(
            clonedRtp.error());
    }
    return ::media::Result<
        MediaProjectMpegTsRuntimeOutputPlan>::success(
        MediaProjectMpegTsRuntimeOutputPlan{
            source.protocol,
            source.muxSessionKind,
            source.emission,
                source.seriesBounds,
            source.scheduledBatchMaximumBytes,
            std::variant<MediaMpegTsUdpOutputPlan,
                         MediaMpegTsRtpOutputPlan>(
                std::in_place_type<MediaMpegTsRtpOutputPlan>,
                std::move(clonedRtp).value())});
}

::media::Result<std::shared_ptr<const MediaProjectMpegTsRuntimeOutputPlan>>
bindMediaTsEncodedTransportLead(
    std::shared_ptr<const MediaProjectMpegTsRuntimeOutputPlan> admitted,
    MediaRunningTime lead, MediaRunningTime encodedReservationLead)
{
    using Result = ::media::Result<std::shared_ptr<const MediaProjectMpegTsRuntimeOutputPlan>>;
    if (!admitted || !admitted->protocol.muxPlan().audioVideoProgram())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Encoded TS activation requires an admitted A/V output plan"));
    const auto& mux = admitted->protocol.muxPlan();
    const auto& emission = admitted->emission;
    if (emission.accessUnitWindow() != mux.transportDecodeLead() ||
        mux.transportDecodeLead() > encodedReservationLead || lead > encodedReservationLead || lead < mux.startupEmissionPreroll() ||
        lead < emission.targetServiceResidence())
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Encoded TS transport lead exceeds the admitted range or excludes required service"));
    if (lead == mux.transportDecodeLead()) return Result::success(std::move(admitted));

    auto parameters = mux.parameters();
    parameters.transportDecodeLead = lead;
    auto boundMux = MediaTsMuxPlan::create(std::move(parameters));
    if (!boundMux) return Result::failure(boundMux.error());
    auto boundEmission = MediaTsDatagramEmissionPlan::create(boundMux.value(),
        emission.videoInitialServiceWindow(), emission.audioInitialServiceWindow(),
        emission.maximumQueuedBytes(), emission.targetServiceResidence());
    if (!boundEmission) return Result::failure(boundEmission.error());
    auto protocol = MediaProjectMpegTsOutputPlan::fromAudioVideoEncodedFacts(std::move(boundMux).value());
    if (!protocol) return Result::failure(protocol.error());
    auto bound = cloneMediaProjectMpegTsRuntimeOutputPlan(*admitted);
    if (!bound) return Result::failure(bound.error());
    bound.value().protocol = std::move(protocol).value();
    bound.value().emission = std::move(boundEmission).value();
    return Result::success(std::make_shared<const MediaProjectMpegTsRuntimeOutputPlan>(
        std::move(bound).value()));
}
} // namespace media::ffmpeg::graph
