#pragma once

#include "internal/graph/model/MediaOutputTransportKind.h"
#include "internal/graph/model/MediaTranscodeParameters.h"
#include "internal/graph/model/RealtimeStreamLayout.h"
#include "internal/graph/planner/avsync/MediaAvSyncPlan.h"
#include "internal/graph/planner/realtime/MediaProjectMpegTsResolvedPipelineFacts.h"
#include "internal/graph/planner/realtime/MediaRealtimeDeploymentEnvelope.h"
#include "media_transcode/Result.h"

#include <functional>
#include <variant>
#include <optional>
#include <string>

namespace media::ffmpeg::graph {

struct MediaAvRtspSynchronizationFacts final {
    MediaRtspPublicationPlan publication;
    MediaRunningTime outputLead;
};

using MediaAvOutputTimingFacts = std::variant<
    std::reference_wrapper<const MediaRealtimeDeploymentEnvelope>, MediaAvRtspSynchronizationFacts>;

struct MediaAvOutputSynchronizationRequest final {
    const std::string& mediaId;
    std::optional<RealtimeOutputStreamLayout> layout;
    std::optional<MediaOutputTransportKind> transport;
    const MediaFrameRateParameters& videoFrameRate;
    int audioSampleRate;
    MediaAvOutputTimingFacts timing;
    const MediaProjectMpegTsResolvedPipelineFacts* mpegTsFacts;
};

class MediaAvOutputSynchronizationPlanner final {
public:
    static ::media::Result<MediaAvSyncPlan> plan(
        const MediaAvOutputSynchronizationRequest& request);
private:
    MediaAvOutputSynchronizationPlanner() = delete;
};

} // namespace media::ffmpeg::graph
