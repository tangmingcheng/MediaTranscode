#include "internal/graph/protocol/mpegts/MediaTsPacketCommitter.h"

#include <utility>

namespace media::ffmpeg::graph {

::media::Status MediaTsPacketCursorCommitter::commit(
    MediaTsPacketCursor& cursor,
    MediaTsPacketCommitToken token)
{
    return cursor.resolve(std::move(token), true);
}

} // namespace media::ffmpeg::graph
