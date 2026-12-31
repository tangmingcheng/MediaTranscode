#pragma once

extern "C" {
#include <libavutil/frame.h>
}

namespace media::ffmpeg::graph {

struct MediaPresentationSurface final {
    AVPixelFormat format;
    AVColorSpace matrix;
    AVColorRange range;
    AVColorTransferCharacteristic transfer;
    AVColorPrimaries primaries;
    AVChromaLocation chroma;

    static MediaPresentationSurface read(AVPixelFormat format, const AVFrame& frame) noexcept
    {
        return {format, frame.colorspace, frame.color_range, frame.color_trc,
                frame.color_primaries, frame.chroma_location};
    }
    bool operator==(const MediaPresentationSurface&) const = default;
};

} // namespace media::ffmpeg::graph
