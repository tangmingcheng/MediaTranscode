#pragma once

#include "internal/graph/protocol/codec/MediaAnnexBStartCode.h"
#include "media_transcode/Result.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace media::ffmpeg::graph {

enum class MediaAnnexBCodec : std::uint8_t {
    H264,
    Hevc
};

class MediaAnnexBAccessUnitValidator final {
public:
    static ::media::Status validate(
        std::span<const std::uint8_t> bytes,
        MediaAnnexBCodec codec)
    {
        if (bytes.empty()) return invalid(codec, "is empty");
        const auto firstPrefix = bytes.first(bytes.size() < 4 ? bytes.size() : 4);
        auto marker = MediaAnnexBStartCode::find(firstPrefix, 0);
        if (!marker || marker->offset != 0)
            return invalid(codec, "does not start each NAL with a start code");
        for (;;) {
            const std::size_t nalBegin = marker->offset + marker->size;
            if (nalBegin >= bytes.size()) {
                return invalid(codec, "contains an empty NAL");
            }
            const auto header = headerBytes(codec);
            if (bytes.size() - nalBegin < header) {
                return invalid(codec, "contains a truncated NAL header");
            }
            marker = MediaAnnexBStartCode::find(bytes, nalBegin + header);
            const auto nalEnd = marker ? marker->offset : bytes.size();
            if (!validHeader(bytes.subspan(nalBegin, nalEnd - nalBegin), codec)) {
                return invalid(codec, "contains an invalid NAL header");
            }
            if (nalEnd == bytes.size()) return ::media::Status::success();
        }
    }

private:
    static std::size_t headerBytes(MediaAnnexBCodec codec) noexcept
    {
        return codec == MediaAnnexBCodec::H264 ? 1u : 2u;
    }

    static bool validHeader(
        std::span<const std::uint8_t> nal,
        MediaAnnexBCodec codec) noexcept
    {
        if (codec == MediaAnnexBCodec::H264) {
            const std::uint8_t type = nal[0] & 0x1Fu;
            return (nal[0] & 0x80u) == 0 && type != 0 && type <= 23;
        }
        const std::uint8_t type = (nal[0] >> 1) & 0x3Fu;
        const std::uint8_t temporalIdPlusOne = nal[1] & 0x07u;
        return (nal[0] & 0x80u) == 0 && type <= 47 &&
            temporalIdPlusOne != 0;
    }

    static ::media::Status invalid(
        MediaAnnexBCodec codec,
        const char* reason)
    {
        return ::media::Status::failure(
            ::media::ErrorInfo::invalidArgument(
                std::string(codec == MediaAnnexBCodec::H264 ? "H264" : "HEVC") +
                " Annex-B access unit " + reason));
    }
};

} // namespace media::ffmpeg::graph
