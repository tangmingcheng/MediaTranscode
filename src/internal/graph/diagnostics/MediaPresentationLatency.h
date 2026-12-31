#pragma once

#include "internal/graph/diagnostics/MediaLatencyHistogram.h"
#include "internal/graph/model/MediaPresentationReceipt.h"

#include <mutex>
#include <string_view>

namespace media::ffmpeg::graph {

// One fixed-size accumulator per physical output. The display worker is the
// only writer. Polling copies the counters before ranking or formatting them.
class MediaPresentationLatency final {
public:
    void reset();
    void observe(std::optional<std::int64_t> receivedAtNs, std::int64_t atSinkNs,
                 const MediaPresentationReceipt& receipt);
    void observeSealedDrop(std::int64_t lagNs);
    void report(std::string_view port, std::string_view stage) const noexcept;

private:
    struct Sample {
        std::uint64_t attempts{};
        std::uint64_t received{};
        std::uint64_t accepted{};
        std::uint64_t invalidTime{};
        std::uint64_t sealedDrops{};
        std::int64_t maximumSealedLagNs{};
        double meanToSinkNs{};
        std::int64_t maxToSinkNs{};
        MediaLatencyHistogram toPlatform;
    };
    mutable std::mutex m_mutex;
    Sample m_sample;
};
} // namespace media::ffmpeg::graph
