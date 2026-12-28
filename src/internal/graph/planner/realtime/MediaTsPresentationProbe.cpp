#include "MediaDemuxPresentationProbe.h"
#include "MediaRealtimeTsInputPlanner.h"

namespace media::ffmpeg::graph {
namespace {

class TsFirstFrame final : public MediaTsVideoPacketProbe {
public:
    explicit TsFirstFrame(const MediaPreparationControl& control) : frame(control), m_control(control) {}

    Status begin(const FFmpegInputStreamSnapshot& video) override
    {
        m_source = &video;
        return m_control.check("TS display probe");
    }

    bool retainForReplay(const AVPacket& packet) const noexcept override
    {
        return m_open || (packet.flags & AV_PKT_FLAG_KEY) != 0;
    }

    Result<bool> observe(const AVPacket& packet, const MediaTsPacketDurationEvidence& duration) override
    {
        if (!m_source || packet.stream_index != m_source->index || m_source->time.timeBase != duration.timeBase)
            return Result<bool>::failure(ErrorInfo::invalidArgument("Invalid TS display probe stream or time base"));
        if (!m_open) {
            auto stream = MediaRealtimeTsInputPlanner::videoStream(*m_source, duration);
            if (!stream) return Result<bool>::failure(stream.error());
            if (auto status = frame.open(*m_source, std::move(stream).value(),
                    MediaPacketIngressEvidence::TransportRead); !status)
                return Result<bool>::failure(status.error());
            m_open = true;
        }
        return frame.observe(packet);
    }

    MediaPresentationFirstFrame frame;

private:
    const MediaPreparationControl& m_control;
    const FFmpegInputStreamSnapshot* m_source = nullptr;
    bool m_open = false;
};

} // namespace

Result<MediaDemuxPresentationProbe> MediaDemuxPresentationProbe::prepareMpegTs(
    const MediaRealtimeRtpTranscodeRequest& request, const MediaPreparationControl& control)
{
    using Probe = Result<MediaDemuxPresentationProbe>;
    TsFirstFrame probe(control);
    auto scan = MediaRealtimeInputPlanner::prepareMpegTs(request, nullptr, &probe);
    if (!scan) return Probe::failure(scan.error());
    if (!probe.frame.product || !scan.value().selectedTsProgram || !scan.value().prepared.valid())
        return Probe::failure(ErrorInfo::notInitialized("Missing TS display preflight products"));
    probe.frame.product->input = std::move(scan).value();
    return Probe::success(std::move(*probe.frame.product));
}

} // namespace media::ffmpeg::graph
