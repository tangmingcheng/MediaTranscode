#pragma once

#include "internal/graph/protocol/mpegts/MediaTsMaterializedStreamConfig.h"

#include <cstdint>
#include <span>
#include <vector>

namespace media::ffmpeg::graph {

class MediaTsValidatedVideoPayload final {
public:
    static ::media::Result<MediaTsValidatedVideoPayload> inspect(
        const MediaTsVideoElementaryStreamContract& contract, std::span<const std::uint8_t> payload);
    const MediaTsVideoElementaryStreamContract& contract() const noexcept { return m_contract; }
    std::span<const std::uint8_t> bytes() const noexcept { return m_payload; }
    std::size_t annexBBytes() const noexcept { return m_annexBBytes; }
private:
    MediaTsValidatedVideoPayload(MediaTsVideoElementaryStreamContract contract,
        std::span<const std::uint8_t> payload, std::size_t annexBBytes)
        : m_contract(contract), m_payload(payload), m_annexBBytes(annexBBytes) {}
    MediaTsVideoElementaryStreamContract m_contract;
    std::span<const std::uint8_t> m_payload;
    std::size_t m_annexBBytes;
};

struct MediaTsVideoFramingSize final {
    std::size_t totalBytes;
    std::size_t parameterSetBytes;
};

class MediaTsVideoAccessUnitFramer final {
public:
    // Bounds one valid AU; this does not bound the number of AUs in a burst.
    // The caller selects parameter-set injection from the mux policy.
    static ::media::Result<std::size_t> maximumFramedPayloadBytes(
        const MediaTsMaterializedVideoConfig& config,
        std::size_t maximumInputPayloadBytes,
        bool injectParameterSets);

    static ::media::Result<MediaTsVideoFramingSize> measure(
        const MediaTsMuxPlan& plan,
        const MediaTsMaterializedVideoConfig& config,
        std::span<const std::uint8_t> payload,
        bool randomAccess);

    static ::media::Result<std::span<const std::uint8_t>> frame(
        const MediaTsMuxPlan& plan,
        const MediaTsMaterializedVideoConfig& config,
        const MediaTsValidatedVideoPayload& payload,
        bool randomAccess,
        std::vector<std::uint8_t>& workspace);
};

} // namespace media::ffmpeg::graph
