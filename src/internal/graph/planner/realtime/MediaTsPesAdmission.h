#pragma once

#include "internal/graph/sync/MediaCanonicalAccessUnitIdentity.h"
#include "internal/graph/time/MediaRunningTime.h"

namespace media::ffmpeg::graph {

enum class MediaTsPesAdmission { Eligible, Reject, DiscardVideoUntilIdr };

// Runtime admission uses the complete original window and peak service.
// Do not infer loss from projected backlog or change startup admission.
inline MediaTsPesAdmission planMediaTsPesAdmission(
    MediaScheduledStream stream, MediaRunningTime minimumService,
    MediaRunningTime transportWindow) noexcept
{
    if (minimumService <= transportWindow) return MediaTsPesAdmission::Eligible;
    return stream == MediaScheduledStream::Video
        ? MediaTsPesAdmission::DiscardVideoUntilIdr : MediaTsPesAdmission::Reject;
}

} // namespace media::ffmpeg::graph
