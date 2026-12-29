#pragma once

#ifdef __linux__
#include "media_transcode/Result.h"

#include <linux/videodev2.h>
#include <cstdint>
#include <optional>
#include <variant>

namespace media::ffmpeg::graph {

struct RkHdmiVideoSignal {
    v4l2_bt_timings timings;
    v4l2_pix_format_mplane layout;
};

struct RkHdmiOpenProbe {};
struct RkHdmiVideoWait {
    std::optional<std::uint32_t> lastSequence;
    std::int64_t elapsedUs;
    std::int64_t periodUs;
    std::uint64_t checks;
    bool confirming;
};
struct RkHdmiAudioLoss { std::uint32_t videoSequence; };
struct RkHdmiSourceChange { std::uint32_t eventSequence; std::uint32_t changes; };
using RkHdmiProbeTrigger = std::variant<RkHdmiOpenProbe, RkHdmiVideoWait, RkHdmiAudioLoss, RkHdmiSourceChange>;

// Read the current wire timing and negotiated memory layout from the session fd.
Result<RkHdmiVideoSignal> probeRkHdmiVideoSignal(int videoDescriptor, const RkHdmiProbeTrigger& trigger);

} // namespace media::ffmpeg::graph
#endif
