#pragma once

#include "internal/graph/model/MediaStreamKind.h"
#include <cstdint>
#include <optional>
#include <limits>
#include "media_transcode/Result.h"

namespace media::ffmpeg::graph {

// Wakes a blocked member to read the shared closure. The group alone owns
// the generation, cutoff and ordered completion of the drain.
class MediaRtpDrainWakeup {
public:
    virtual ~MediaRtpDrainWakeup() = default;
    virtual void notifyRtpDrain() noexcept = 0;
};

enum class MediaAvSourceCloseReason : std::uint8_t { SenderLeft, GroupClose };

// Frozen from the locked protocol member and its prepared input wait contract.
// All times here are absolute steady-clock nanoseconds, never master time.
struct MediaAvSourceDrainMember final {
    std::uint64_t ingressGeneration;
    std::uint32_t ssrc;
    MediaAvSourceCloseReason reason;
    std::int64_t observedAtNs;
    std::int64_t closeDeadlineNs;
    bool operator==(const MediaAvSourceDrainMember&) const = default;
};

// The caller supplies the already planned per-member reorder bound. This does
// not infer a deployment allowance or extend a previously frozen cutoff.
inline ::media::Result<MediaAvSourceDrainMember> makeMediaAvSourceDrainMember(
    std::uint64_t ingressGeneration, std::uint32_t ssrc, MediaAvSourceCloseReason reason,
    std::int64_t observedAtNs, std::int64_t maximumReorderDelayNs)
{
    if (observedAtNs <= 0 || maximumReorderDelayNs <= 0 ||
        observedAtNs > (std::numeric_limits<std::int64_t>::max)() - maximumReorderDelayNs)
        return ::media::Result<MediaAvSourceDrainMember>::failure(::media::ErrorInfo::invalidArgument(
            "RTP closing requires exact member identity and representable planned reorder cutoff"));
    return ::media::Result<MediaAvSourceDrainMember>::success({ingressGeneration, ssrc, reason,
        observedAtNs, observedAtNs + maximumReorderDelayNs});
}

struct MediaAvSourceDrainRequest final {
    std::uint64_t playbackGeneration;
    MediaAvSourceDrainMember video;
    std::optional<MediaAvSourceDrainMember> audio;
};
struct MediaAvSourceDrainMemberProgress final {
    std::optional<std::uint64_t> acceptedFrontier;
    bool drained = false;
};
struct MediaAvSourceDrainSnapshot final {
    MediaAvSourceDrainRequest request;
    MediaAvSourceDrainMemberProgress video;
    std::optional<MediaAvSourceDrainMemberProgress> audio;
    bool complete() const noexcept
    { return video.drained && (!audio || audio->drained); }
};
} // namespace media::ffmpeg::graph
