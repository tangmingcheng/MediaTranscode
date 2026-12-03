#pragma once

#include "internal/graph/model/MediaEncoderOpenContract.h"
#include "media_transcode/Result.h"

struct AVCodecContext;

namespace media::ffmpeg::graph {

class MediaEncoderOpenContractAdapter final {
public:
    static ::media::Status applyForcedIdr(AVCodecContext& context, bool required);
    static ::media::Status verifyForcedIdr(const AVCodecContext& context, bool required);
    static void applyLowLatency(AVCodecContext& context, bool lowLatency) noexcept;
    static ::media::Status applyOutputBuffering(
        AVCodecContext& context, MediaEncoderOutputBuffering buffering);
    static ::media::Status verifyOutputBuffering(
        const AVCodecContext& context, MediaEncoderOutputBuffering buffering);
    static ::media::Status applyBeforeOpen(
        AVCodecContext& context,
        const MediaEncoderOpenContract& contract);

    static ::media::Status validateEquivalentReadback(
        const AVCodecContext& productionProbe,
        const AVCodecContext& packetLayoutProbe,
        const MediaEncoderOpenContract& contract);

    MediaEncoderOpenContractAdapter() = delete;
};

} // namespace media::ffmpeg::graph
