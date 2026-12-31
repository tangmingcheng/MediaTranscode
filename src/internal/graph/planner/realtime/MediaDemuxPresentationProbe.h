#pragma once
#include "MediaPresentationSurface.h"

#include "MediaRealtimeInputPlanner.h"
#include "internal/graph/runtime/resource/MediaPreparationControl.h"
#include "MediaPresentationVideoPlanner.h"
#include "internal/graph/runtime/buffer/MediaPreparedVideoDecoder.h"

#include "MediaVideoDecoderReplay.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoDecoderCodecApi.h"

namespace media::ffmpeg::graph {

struct MediaDemuxPresentationProbe final {
    MediaPreparedRealtimeInputScan input;
    MediaVideoSourcePlan video;
    MediaVideoSourceTiming timing;
    std::shared_ptr<MediaPreparedVideoDecoder> decoder;
    MediaPresentationSurface surface;
    std::uint64_t decoderSurfaceBytes;
    std::size_t maximumPacketBytes;

    static Result<MediaDemuxPresentationProbe> prepareRtsp(
        const MediaRealtimeRtpTranscodeRequest& request, const MediaPreparationControl& control);
    static Result<MediaDemuxPresentationProbe> prepareMpegTs(
        const MediaRealtimeRtpTranscodeRequest& request, const MediaPreparationControl& control);
};

// The demux session owns the stream snapshot for the entire synchronous probe.
class MediaPresentationFirstFrame final {
public:
    explicit MediaPresentationFirstFrame(const MediaPreparationControl& control) : m_control(control) {}
    Status open(const FFmpegInputStreamSnapshot& source, MediaInputVideoStreamInfo stream,
        MediaPacketIngressEvidence ingress);
    Result<bool> observe(const AVPacket& packet);
    std::optional<MediaDemuxPresentationProbe> product;

private:
    const MediaPreparationControl& m_control;
    const FFmpegInputStreamSnapshot* m_source = nullptr;
    MediaInputVideoStreamInfo m_stream;
    MediaVideoSourceTiming m_timing;
    std::optional<MediaPresentationVideoPlan> m_selected;
    std::size_t m_limit = 0;
    std::optional<MediaVideoDecoderPreparationStoragePlan> m_capacity;
    std::optional<MediaPreparationStorageLease> m_storage;
    CodecResolverDecoderContextBuildResult m_decoder;
    std::shared_ptr<MediaVideoDecoderCodecApi> m_codec;
    FramePtr m_frame;
};

} // namespace media::ffmpeg::graph
