#pragma once
#include "internal/graph/model/MediaDecoderOpaqueRetention.h"
#include <optional>
#include <string_view>
struct AVCodecContext;
namespace media::ffmpeg::graph {
class MediaDecoderOpaqueRetentionAdapter final {
public:
    static bool supportsDecoder(std::string_view decoder, std::string_view hardwareBackend);
    static std::optional<MediaDecoderOpaqueRetention> readAfterOpen(
        const AVCodecContext& context, std::string_view hardwareBackend);
};
}
