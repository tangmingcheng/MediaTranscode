#pragma once

#include "internal/graph/runtime/buffer/MediaPreparedVideoDecoder.h"
#include "internal/graph/planner/video/MediaVideoDecoderPreparationStoragePlan.h"
#include "internal/graph/planner/video/MediaVideoSourcePlan.h"
#include "internal/graph/runtime/resource/MediaPreparationControl.h"
#include <functional>

namespace media::ffmpeg::graph {

// Synchronous borrow. The probe retains ownership until the decoder is handed off.
struct MediaVideoDecoderReplay final {
    MediaPreparationStorageLease& storage;
    CodecResolverDecoderContextBuildResult& decoder;
    ::media::ffmpeg::FramePtr& firstFrame;
    const MediaHardwareDescriptor& frameContract;
    std::size_t maximumAccessUnitBytes;
    const MediaVideoDecoderPreparationStoragePlan& decoderStorage;
    std::function<void()> releaseProbe;

    Status restart(const FFmpegInputStreamSnapshot& source,
        const MediaVideoSourcePlan& plan, const MediaPreparationControl& control);
    Result<std::shared_ptr<MediaPreparedVideoDecoder>> prepare(
        const FFmpegInputStreamSnapshot& source, const MediaVideoSourcePlan& plan,
        const MediaPreparationControl& control);
};

} // namespace media::ffmpeg::graph
