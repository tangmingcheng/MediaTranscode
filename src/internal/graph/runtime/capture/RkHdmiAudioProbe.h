#pragma once

#ifdef __linux__
#include "media_transcode/Result.h"

#include <optional>

namespace media::ffmpeg::graph {

// An empty value means that the receiver positively reported no audio packets.
// The descriptor belongs to the prepared V4L2 session.
Result<std::optional<int>> probeRkHdmiAudioRate(int videoDescriptor);

} // namespace media::ffmpeg::graph
#endif
