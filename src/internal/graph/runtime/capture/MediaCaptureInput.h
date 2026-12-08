#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "media_transcode/Result.h"

#include <optional>
#include <string>

namespace media::ffmpeg::graph {

struct MediaCaptureAudioFacts {
    int sampleRate;
    int channels;
    AVSampleFormat format;
    int periodSamples;

    AVCodecID pcmCodec() const noexcept { return av_get_pcm_codec(format, -1); }
};

struct MediaCaptureInputFacts {
    int width;
    int height;
    AVPixelFormat pixelFormat;
    AVRational frameRate;
    AVRational timestampTimeBase;
    std::optional<MediaCaptureAudioFacts> audio;
};

class MediaCaptureInput {
public:
    virtual ~MediaCaptureInput() = default;
    static Result<std::unique_ptr<MediaCaptureInput>> open(const std::string& deviceId);
    virtual const MediaCaptureInputFacts& facts() const noexcept = 0;
    virtual Result<void> startVideo(std::uint32_t plannedBufferCount) = 0;
    virtual Result<FramePtr> readVideo() = 0;
    virtual Result<void> startAudio() = 0;
    virtual Result<FramePtr> readAudio(int maxSamples) = 0;
};

} // namespace media::ffmpeg::graph
