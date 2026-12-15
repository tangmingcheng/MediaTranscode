#pragma once

#include "internal/graph/time/MediaRunningTime.h"

#include "internal/graph/diagnostics/MediaTsPublicationObservation.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace media::ffmpeg::graph {

enum class MediaWireMediaBoundary : std::uint8_t {
    None,
    VideoRandomAccessUnitEnd,
    VideoRandomAccessUnitBegin,
    VideoRandomAccessUnitFragment,
    VideoRandomAccessUnitComplete,
    VideoMedia
};

inline MediaWireMediaBoundary mediaDatagramAccessUnitBoundary(
    MediaWireMediaBoundary finalBoundary, std::size_t index, std::size_t count) noexcept
{
    if (finalBoundary != MediaWireMediaBoundary::VideoRandomAccessUnitEnd)
        return finalBoundary;
    if (count == 1) return MediaWireMediaBoundary::VideoRandomAccessUnitComplete;
    if (index == 0) return MediaWireMediaBoundary::VideoRandomAccessUnitBegin;
    if (index + 1 == count) return MediaWireMediaBoundary::VideoRandomAccessUnitEnd;
    return MediaWireMediaBoundary::VideoRandomAccessUnitFragment;
}

// Diagnostic provenance only. Scheduling uses canonicalDeadline below.
struct MediaWireProtocolDeadlineObservation final {
    MediaRunningTime originalDeadline;
    MediaRunningTime prefixCompletionLimit;
    MediaRunningTime materializedAt;
    std::optional<MediaTsPublicationObservation> publication;
    // A leading RTP report protects this media publication; these are not its own protocol deadlines.
    bool protectsMediaPublication;
    friend bool operator==(const MediaWireProtocolDeadlineObservation&,
                           const MediaWireProtocolDeadlineObservation&) = default;
};

struct MediaWireDatagramLayout {
    std::uint64_t generation;
    std::uint64_t endpointId;
    std::uint64_t payloadOffset;
    std::uint64_t payloadSize;
    MediaRunningTime canonicalRelease;
    MediaRunningTime canonicalDeadline;
    MediaWireMediaBoundary mediaBoundary;
    std::optional<MediaWireProtocolDeadlineObservation> protocolDeadlineObservation;
    std::optional<std::uint64_t> minimumPacingRate;

    friend bool operator==(const MediaWireDatagramLayout&,
                           const MediaWireDatagramLayout&) = default;
};

struct MediaWireDatagramDescriptor final : MediaWireDatagramLayout {
    std::uint64_t globalSequence;
    friend bool operator==(const MediaWireDatagramDescriptor&,
                           const MediaWireDatagramDescriptor&) = default;
};

} // namespace media::ffmpeg::graph
