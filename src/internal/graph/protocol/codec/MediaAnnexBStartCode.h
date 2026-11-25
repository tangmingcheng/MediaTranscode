#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>

namespace media::ffmpeg::graph {

struct MediaAnnexBStartCode final {
    std::size_t offset;
    std::size_t size;

    static std::optional<MediaAnnexBStartCode> find(
        std::span<const std::uint8_t> bytes, std::size_t from) noexcept
    {
        if (from > bytes.size() || bytes.size() - from < 3) return std::nullopt;
        // Only a 0x01 preceded by at least two zeroes can terminate a prefix.
        // Keep the longest prefix entirely inside the requested search range.
        std::size_t cursor = from + 2;
        while (cursor < bytes.size()) {
            const auto* one = static_cast<const std::uint8_t*>(
                std::memchr(bytes.data() + cursor, 1, bytes.size() - cursor));
            if (!one) break;
            const auto end = static_cast<std::size_t>(one - bytes.data());
            if (one[-1] == 0 && one[-2] == 0) {
                const std::size_t length = end - from >= 3 && one[-3] == 0 ? 4 : 3;
                return MediaAnnexBStartCode{end + 1 - length, length};
            }
            cursor = end + 1;
        }
        return std::nullopt;
    }
};

} // namespace media::ffmpeg::graph
