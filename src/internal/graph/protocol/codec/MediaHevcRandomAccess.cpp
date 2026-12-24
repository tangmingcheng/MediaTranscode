#include "MediaHevcRandomAccess.h"
#include "MediaVideoNalUnitScanner.h"

namespace media::ffmpeg::graph {
namespace {
// ITU-T H.265 table 7-1. Only RASL can depend on pictures before the initial IRAP.
enum class Picture { None, OpenAccess, Rasl, Radl, Other, Invalid };

void observeNal(void* state, std::span<const std::uint8_t> nal)
{
    auto& picture = *static_cast<Picture*>(state);
    const auto type = (nal[0] >> 1U) & 0x3fU;
    if (type >= 32) return;
    if ((nal[0] & 1U) || (nal[1] >> 3U)) {
        picture = Picture::Invalid;
        return;
    }
    Picture next = Picture::Other;
    switch (type) {
    case 6: case 7: next = Picture::Radl; break;
    case 8: case 9: next = Picture::Rasl; break;
    case 16: case 21: next = Picture::OpenAccess; break; // BLA_W_LP or CRA_NUT
    }
    picture = picture == Picture::None || picture == next ? next : Picture::Invalid;
}
} // namespace

::media::Result<bool> MediaHevcRandomAccess::admit(
    int streamIndex, bool key, std::span<const std::uint8_t> bytes)
{
    using Decision = ::media::Result<bool>;
    if (streamIndex != m_streamIndex || m_phase == Phase::Continuous ||
        (m_phase == Phase::AwaitKey && !key))
        return Decision::success(true); // Initial non-key admission belongs to the start gate.

    Picture picture = Picture::None;
    auto status = MediaVideoNalUnitScanner::visit(bytes, MediaAnnexBCodec::Hevc,
        MediaEncodedPacketLayout::startCodeDelimited(), &picture, observeNal);
    if (!status) return Decision::failure(status.error());
    if (picture == Picture::Invalid)
        return Decision::failure(::media::ErrorInfo::invalidArgument(
            "HEVC random access requires single-layer access units"));
    if (picture == Picture::None) return Decision::success(true);
    if (m_phase == Phase::AwaitKey) {
        m_phase = picture == Picture::OpenAccess ? Phase::Leading : Phase::Continuous;
    } else if (picture == Picture::Rasl) {
        return Decision::success(false);
    } else if (picture != Picture::Radl) {
        m_phase = Phase::Continuous;
    }
    return Decision::success(true);
}

} // namespace media::ffmpeg::graph
