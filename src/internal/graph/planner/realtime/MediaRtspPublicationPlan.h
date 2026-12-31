#pragma once

#include <cstdint>
#include <string>

namespace media::ffmpeg::graph {

struct MediaRtspPublicationPlan final {
    enum class Transport { Unspecified, InterleavedTcp };
    MediaRtspPublicationPlan() = default;
    static MediaRtspPublicationPlan interleavedTcp(const std::string& destination, std::int64_t recoveryBudgetNs)
    {
        MediaRtspPublicationPlan plan;
        plan.url = destination;
        plan.recoveryIoBudgetNs = recoveryBudgetNs;
        plan.transport = Transport::InterleavedTcp;
        return plan;
    }
    std::string url;
    Transport transport{};
    std::int64_t recoveryIoBudgetNs{};
    bool valid() const { return recoveryIoBudgetNs > 0 && !url.empty() && transport == Transport::InterleavedTcp; }
    const char* transportName() const { return transport == Transport::InterleavedTcp ? "tcp" : ""; }
    friend bool operator==(const MediaRtspPublicationPlan&, const MediaRtspPublicationPlan&) = default;
};

} // namespace media::ffmpeg::graph
