#pragma once

#include "internal/graph/planner/audio/MediaResolvedAudioOutputPlan.h"
#include "internal/graph/planner/audio/capability/MediaAudioDecoderCapabilityProvider.h"

namespace media::ffmpeg::graph {

struct MediaAudioFrameGeometry final {
    std::string sampleFormat;
    std::string channelLayout;
    int sampleRate;
    int channels;
    std::int64_t maximumBlockSamples;

    static MediaAudioFrameGeometry fromDecoder(const MediaSelectedAudioDecoder& decoder)
    {
        return {decoder.outputSampleFormat, decoder.outputChannelLayout, decoder.outputSampleRate,
                decoder.outputChannels, decoder.maximumOutputBlockInputSamples};
    }
};

struct MediaSelectedAudioResampler final {
    int inputSampleRate;
    int outputSampleRate;
    std::int64_t maximumInputBlockSamples;
    std::int64_t maximumOutputBlockSamples;
};

class MediaAudioResamplerCapabilityProvider final {
public:
    static ::media::Result<MediaSelectedAudioResampler> verify(
        const MediaAudioFrameGeometry& geometry,
        const MediaResolvedAudioOutputPlan& output);

private:
    MediaAudioResamplerCapabilityProvider() = delete;
};

} // namespace media::ffmpeg::graph
