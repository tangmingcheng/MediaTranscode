#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "media_transcode/Result.h"

#include <cstdint>
#include <optional>
#include <string>

namespace media::ffmpeg::graph {

struct MediaCaptureAudioFacts {
    int sampleRate;
    int channels;
    AVSampleFormat format;
    int periodSamples;
    std::uint64_t bufferSamples;

    AVRational timestampTimeBase() const noexcept { return {1, sampleRate}; }

    void describe(AVCodecParameters& parameters) const noexcept
    {
        parameters.codec_type = AVMEDIA_TYPE_AUDIO;
        parameters.codec_id = av_get_pcm_codec(format, -1);
        parameters.format = format;
        parameters.sample_rate = sampleRate;
        av_channel_layout_default(&parameters.ch_layout, channels);
    }
};

struct MediaCaptureInputFacts {
    int width;
    int height;
    AVPixelFormat pixelFormat;
    AVRational frameRate;
    AVRational timestampTimeBase;
    std::uint32_t deviceResidentVideoBuffers;
    std::uint32_t videoImageBytes;
    std::optional<MediaCaptureAudioFacts> audio;
    // Independent hardware storage, with a software surface layout for accounting.
    std::optional<AVPixelFormat> hardwareSurfaceFormat;
};

struct MediaCapturedVideo final {
    FramePtr frame;
    // Host steady clock at device dequeue, before conversion or graph retention.
    std::int64_t receivedAtNs;
};

class MediaCaptureInput {
public:
    virtual ~MediaCaptureInput() = default;
    static Result<std::unique_ptr<MediaCaptureInput>> open(const std::string& deviceId);
    virtual const MediaCaptureInputFacts& facts() const noexcept = 0;
    virtual bool offersIndependentHardwareFrames() const noexcept { return false; }
    virtual Result<void> prepareIndependentHardwareFrames()
    {
        return Result<void>::failure(ErrorInfo::unsupported("capture device has no independent hardware frames"));
    }
    virtual Result<void> startVideo(std::uint32_t plannedBufferCount) = 0;
    // Both tracks use the host monotonic epoch. PTS identifies the first
    // active pixel or first PCM sample. Duration uses the advertised time base.
    virtual Result<MediaCapturedVideo> readVideo() = 0;
    virtual Result<void> stop() = 0;
    virtual Result<void> startAudio() = 0;
    virtual Result<FramePtr> readAudio(int maxSamples) = 0;
};

} // namespace media::ffmpeg::graph
