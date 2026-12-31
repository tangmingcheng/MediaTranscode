#pragma once

#include <cstdint>

namespace media::ffmpeg::graph {

enum class MediaPresentationWait : std::uint8_t {
    None,
    Disconnected,
    Inactive,
    DisplayOwner,
    Controller,
    Plane,
    Topology,
    Retirement,
    Media
};

inline const char* mediaPresentationWaitName(MediaPresentationWait reason) noexcept
{
    switch (reason) {
    case MediaPresentationWait::None: return "none";
    case MediaPresentationWait::Disconnected: return "disconnected";
    case MediaPresentationWait::Inactive: return "inactive";
    case MediaPresentationWait::DisplayOwner: return "display_owner";
    case MediaPresentationWait::Controller: return "controller";
    case MediaPresentationWait::Plane: return "plane";
    case MediaPresentationWait::Topology: return "topology";
    case MediaPresentationWait::Media: return "media";
    case MediaPresentationWait::Retirement: return "retirement";
    }
    return "unknown";
}

} // namespace media::ffmpeg::graph
