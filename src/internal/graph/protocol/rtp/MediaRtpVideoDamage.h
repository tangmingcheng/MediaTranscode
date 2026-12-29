#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

namespace media::ffmpeg::graph {

// Only defects proved from the current video payload or picture belong here.
// Contract, capacity and implementation errors travel through Result::failure.
struct MediaRtpVideoDamage final {
    struct Header final {
        std::size_t offset;
        std::size_t octets;
    };

    std::string_view reason; // Static protocol diagnostic, never borrowed packet data.
    std::optional<Header> header; // Absent for reassembled picture errors.
};

} // namespace media::ffmpeg::graph
