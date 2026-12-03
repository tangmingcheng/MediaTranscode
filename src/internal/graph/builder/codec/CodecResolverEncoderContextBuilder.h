#pragma once

#include "internal/graph/runtime/ffmpeg/FFmpegRAII.h"
#include "internal/graph/core/MediaNodeOptions.h"
#include "internal/graph/model/MediaGraphTypes.h"
#include "internal/graph/model/MediaVideoExecutionContract.h"
#include "internal/graph/builder/codec/CodecResolverEncoderFormatPlanner.h"

#include <optional>
#include "media_transcode/Result.h"

extern "C" {
#include <libavutil/pixfmt.h>
}

struct AVBufferRef;

namespace media::ffmpeg::graph {

struct MediaVideoEncoderFrameInput {
    MediaRational sampleAspectRatio;
    AVColorRange colorRange;
    AVColorPrimaries colorPrimaries;
    AVColorTransferCharacteristic colorTransfer;
    AVColorSpace colorSpace;
};

struct CodecResolverEncoderContextBuildRequest {
    std::optional<MediaVideoEncoderFrameInput> frameInput;
    const MediaNodeOptions* options = nullptr;
    AVBufferRef* hardwareDevice = nullptr;
    std::optional<MediaVideoLineagePropagation> preparationLineage;
};

// Captured at the original open, including the planner's hardware pool options.
// Retains the device, never an old encoder or hardware frame pool.
struct CodecResolverEncoderReopenRecipe final {
    MediaVideoEncoderFrameInput frameInput;
    MediaNodeOptions options;
    ::media::ffmpeg::BufferRefPtr hardwareDevice;
    std::optional<MediaVideoLineagePropagation> preparationLineage;
    MediaVideoEncoderGenerationReset generationReset;
    bool ownsHardwareFramesPool;
};

struct CodecResolverEncoderContextBuildResult {
    ::media::ffmpeg::CodecContextPtr context;
    AVPixelFormat hardwareFramesFormat = AV_PIX_FMT_NONE;
    AVPixelFormat surfaceSoftwareFormat = AV_PIX_FMT_NONE;
};

class CodecResolverEncoderContextBuilder final {
public:
    static ::media::Result<CodecResolverEncoderContextBuildResult> build(
        const CodecResolverEncoderContextBuildRequest& request);

private:
    CodecResolverEncoderContextBuilder() = default;
};

} // namespace media::ffmpeg::graph
