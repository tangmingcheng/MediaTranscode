#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>

namespace media::ffmpeg::graph {

// HdrHistogram integer geometry, nanoseconds with two significant digits.
// Bucket zero is linear. Each successive octave doubles the interval width.
// Cover the full positive steady-clock delta without resizing or clamping.
class MediaLatencyHistogram final {
    static constexpr unsigned half = std::bit_ceil(100u);
    static constexpr unsigned linearBits = std::bit_width(half);
    static constexpr unsigned lastShift = std::numeric_limits<std::int64_t>::digits - linearBits;
    std::array<std::uint64_t, (lastShift + 2) * half> m_bins{};
    std::uint64_t m_samples{};
    double m_mean{};
    std::uint64_t m_max{};

public:
    void record(std::int64_t elapsedNs) noexcept
    {
        if (elapsedNs < 0) return;
        const auto value = static_cast<std::uint64_t>(elapsedNs);
        const auto bits = static_cast<unsigned>(std::bit_width(value));
        const auto shift = bits > linearBits ? bits - linearBits : 0u;
        ++m_bins[shift * half + (value >> shift)];
        ++m_samples;
        m_mean += (static_cast<double>(value) - m_mean) / static_cast<double>(m_samples);
        m_max = (std::max)(m_max, value);
    }

    std::uint64_t samples() const noexcept { return m_samples; }
    double meanNs() const noexcept { return m_mean; }
    std::uint64_t maxNs() const noexcept { return m_max; }

    // Nearest rank. Report the upper equivalent value, bounded by the actual maximum.
    template<unsigned Percent>
    std::uint64_t percentileUpperNs() const noexcept
    {
        static_assert(Percent > 0 && Percent <= 100);
        auto rank = m_samples / 100 * Percent + (m_samples % 100 * Percent + 99) / 100;
        for (unsigned index = 0; index < m_bins.size(); ++index) {
            if (rank > m_bins[index]) {
                rank -= m_bins[index];
                continue;
            }
            const auto shift = index < half ? 0u : index / half - 1;
            const std::uint64_t subBucket = index - shift * half;
            return (std::min)(m_max, ((subBucket + 1) << shift) - 1);
        }
        return m_max;
    }
};
} // namespace media::ffmpeg::graph
