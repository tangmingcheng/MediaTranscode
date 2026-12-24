#include "MediaDemuxPresentationProbe.h"
#include "MediaPreparedReadInterruptGuard.h"
#include "internal/graph/runtime/ffmpeg/FFmpegPacketPayloadFootprint.h"

namespace media::ffmpeg::graph {

Result<MediaDemuxPresentationProbe> MediaDemuxPresentationProbe::prepareRtsp(
    const MediaRealtimeRtpTranscodeRequest& request, const MediaPreparationControl& control)
{
    using Probe = Result<MediaDemuxPresentationProbe>;
    MediaPipelinePlannerOptions options(false, false, true);
    if (auto status = MediaRealtimeInputPlanner::applyNetworkOptions(request, options); !status)
        return Probe::failure(status.error());
    if (options.probeSizeBytes <= 0 || options.rtspTransport.empty())
        return Probe::failure(ErrorInfo::invalidArgument("Missing RTSP transport or probe bound"));
    auto scan = MediaRealtimeInputPlanner::prepare(request, options, nullptr);
    if (!scan) return Probe::failure(scan.error());
    auto& input = scan.value();
    const auto& video = input.streams.video;
    const auto* snapshot = input.prepared.inputStreamSnapshot(video.streamIndex);
    auto* session = input.prepared.genericPreparationSession();
    if (!session || !snapshot || !session->replay.empty() || session->nextLiveOrdinal)
        return Probe::failure(ErrorInfo::notInitialized("Missing fresh RTSP demux session"));
    // Keep the selected stream identical across preflight, replay and live demux.
    for (unsigned i = 0; i < session->context->nb_streams; ++i) {
        auto* stream = session->context->streams[i];
        if (stream->index != video.streamIndex) stream->discard = AVDISCARD_ALL;
    }
    MediaPresentationFirstFrame frame(control);
    if (auto status = frame.open(*snapshot, video); !status) return Probe::failure(status.error());
    std::atomic_bool stopped{false};
    std::stop_callback cancel(control.cancellation, [&] { stopped.store(true); });
    MediaPreparedReadInterruptGuard guard(*session->context, control.deadline, stopped);
    auto remaining = static_cast<std::uint64_t>(options.probeSizeBytes);
    while (!frame.product) {
        if (auto status = control.check("RTSP display read"); !status) return Probe::failure(status.error());
        auto packet = ::media::ffmpeg::makePacket();
        if (!packet) return Probe::failure(ErrorInfo::allocationFailed("RTSP preflight packet"));
        const auto result = av_read_frame(session->context.get(), packet.get());
        if (auto status = control.check("RTSP display read"); !status) return Probe::failure(status.error());
        if (result < 0) return Probe::failure(ErrorInfo::ffmpegFailure("RTSP display av_read_frame", result));
        const auto ordinal = session->nextLiveOrdinal++;
        if (packet->stream_index != video.streamIndex ||
            (session->replay.empty() && !(packet->flags & AV_PKT_FLAG_KEY))) continue;
        const auto bytes = ffmpegPacketPayloadFootprintBytes(*packet);
        constexpr auto owner = sizeof(AVPacket) + sizeof(MediaDemuxPreparedPacket) + AV_INPUT_BUFFER_PADDING_SIZE;
        if (!bytes || remaining < owner || *bytes > remaining - owner)
            return Probe::failure(ErrorInfo::invalidArgument("RTSP display replay exceeds probe capacity"));
        remaining -= owner + *bytes;
        auto ready = frame.observe(*packet);
        if (!ready) return Probe::failure(ready.error());
        session->replay.push_back({std::move(packet),
            {MediaDemuxPacketOrigin::PostFindStreamInfoPreparedRead, ordinal}});
    }
    guard.restore();
    frame.product->input = std::move(input);
    return Probe::success(std::move(*frame.product));
}

} // namespace media::ffmpeg::graph
