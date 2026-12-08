#include "internal/graph/runtime/buffer/MediaProtocolDatagramCommitLease.h"

namespace media::ffmpeg::graph {

::media::Status MediaProtocolDatagramCommitTransaction::resolveNextPrefix(
    std::size_t count, bool submitted) noexcept
{
    if (!m_reservation) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "protocol datagram commit transaction is inactive"));
    }
    if (count > m_size - m_resolved) {
        m_reservation.reset();
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "protocol datagram commit prefix exceeds its reservation"));
    }
    if (count == 0) return ::media::Status::success();
    auto committed = m_reservation->resolveNextPrefix(count, submitted);
    if (!committed) {
        m_reservation.reset();
        return committed;
    }
    m_resolved += count;
    if (m_resolved == m_size) m_reservation.reset();
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
