#pragma once

namespace media::ffmpeg::graph {

// A complete coded picture has a presentation time, but no inferred duration.
// RASL may be decoded only if the associated IRAP was reached continuously.
enum class MediaVideoAccessUnitPoint { Regular, Recovery, Rasl };

} // namespace media::ffmpeg::graph
