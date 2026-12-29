#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

namespace media::ffmpeg::graph {

// Only defects proved from the current video payload or picture belong here.
// Contract, capacity and implementation errors travel through Result::failure.
struct MediaRtpVideoDamage final {
    std::string_view reason; // Static protocol diagnostic, never borrowed packet data.
    std::optional<std::size_t> payloadOffset; // Absent for reassembled picture errors.
};

} // namespace media::ffmpeg::graph
