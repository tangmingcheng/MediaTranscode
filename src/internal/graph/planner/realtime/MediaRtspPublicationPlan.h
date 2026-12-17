#pragma once

#include <string>

namespace media::ffmpeg::graph {

struct MediaRtspPublicationPlan final {
    enum class Transport { Unspecified, InterleavedTcp };
    MediaRtspPublicationPlan() = default;
    static MediaRtspPublicationPlan interleavedTcp(const std::string& destination)
    {
        MediaRtspPublicationPlan plan;
        plan.url = destination;
        plan.transport = Transport::InterleavedTcp;
        return plan;
    }
    std::string url;
    Transport transport{};
    bool valid() const { return !url.empty() && transport == Transport::InterleavedTcp; }
    const char* transportName() const { return transport == Transport::InterleavedTcp ? "tcp" : ""; }
    friend bool operator==(const MediaRtspPublicationPlan&, const MediaRtspPublicationPlan&) = default;
};

} // namespace media::ffmpeg::graph
