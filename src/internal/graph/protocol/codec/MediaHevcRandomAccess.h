#pragma once

#include "media_transcode/Result.h"
#include <cstdint>
#include <span>

namespace media::ffmpeg::graph {

// Single-layer Annex B access units in decode order. Owned by one demux session.
class MediaHevcRandomAccess final {
public:
    explicit MediaHevcRandomAccess(int streamIndex) : m_streamIndex(streamIndex) {}
    ::media::Result<bool> admit(int streamIndex, bool key, std::span<const std::uint8_t> bytes);

private:
    enum class Phase { AwaitKey, Leading, Continuous };
    int m_streamIndex;
    Phase m_phase = Phase::AwaitKey;
};

} // namespace media::ffmpeg::graph
