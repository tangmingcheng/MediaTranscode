#pragma once

#include "internal/graph/runtime/buffer/MediaBufferRef.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/time/MediaRunningTime.h"
#include "internal/graph/nodes/sync/MediaAvSchedulerVideoProgress.h"

#include <optional>
#include <cstdint>

namespace media::ffmpeg::graph {

enum class MediaAvSchedulerCommitKind { Video, Audio, Terminal };
enum class MediaAvAudioReleaseProof { None, EncodedVideo, SealedVideoGap };

struct MediaAvSchedulerPendingCommit final {
    MediaAvSchedulerCommitKind kind;
    bool terminalFinishes = false;
    std::optional<std::uint64_t> generation;
    std::optional<MediaRunningTime> scheduledAt;
    std::optional<MediaAvSchedulerVideoProgress> videoProgress;
    MediaAvAudioReleaseProof audioRelease = MediaAvAudioReleaseProof::None;
};

} // namespace media::ffmpeg::graph
