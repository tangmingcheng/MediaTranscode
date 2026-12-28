#include "internal/graph/protocol/mpegts/MediaTsPesProvenanceTimeline.h"

#include <algorithm>
#include <limits>
#include <array>

namespace media::ffmpeg::graph {
namespace {

constexpr std::uint64_t PacketBytes = 188;
constexpr std::array<std::uint8_t, 3> PesStartCode{0, 0, 1};
constexpr auto LengthOffset = PesStartCode.size() + 1; // stream_id
constexpr auto PrefixSize = LengthOffset + sizeof(std::uint16_t);

::media::Status invalid(const char* message)
{
    return ::media::Status::failure(::media::ErrorInfo::invalidArgument(message));
}

} // namespace

MediaTsPesProvenanceTimeline::MediaTsPesProvenanceTimeline(
    std::size_t capacity,
    std::uint64_t maximumPositionRegressionBytes) noexcept
    : m_capacity(capacity)
    , m_maximumPositionRegressionBytes(maximumPositionRegressionBytes)
{
}

::media::Result<MediaTsPesProvenanceTimeline> MediaTsPesProvenanceTimeline::create(
    std::size_t packetStride,
    std::size_t capacity,
    std::uint64_t maximumPositionRegressionBytes)
{
    if (packetStride != PacketBytes) {
        return ::media::Result<MediaTsPesProvenanceTimeline>::failure(
            ::media::ErrorInfo::unsupported("PES provenance supports only 188-byte MPEG-TS packets"));
    }
    if (capacity == 0) {
        return ::media::Result<MediaTsPesProvenanceTimeline>::failure(
            ::media::ErrorInfo::invalidArgument("PES provenance capacity must be positive"));
    }
    return ::media::Result<MediaTsPesProvenanceTimeline>::success(
        MediaTsPesProvenanceTimeline(capacity, maximumPositionRegressionBytes));
}

::media::Status MediaTsPesProvenanceTimeline::trackPid(std::uint16_t pid)
{
    if (pid == 0 || pid >= 0x1FFF) return invalid("PES provenance PID is not an elementary PID");
    if (m_selection) {
        if (m_selection->selectedPids.contains(pid)) {
            return ::media::Status::success();
        }
        if (m_selection->knownPids.contains(pid)) {
            return ::media::Status::success();
        }
        return m_selection->unexpectedPidPolicy ==
                MediaTsUnexpectedElementaryPidPolicy::Ignore
            ? ::media::Status::success()
            : invalid("PES provenance rejects an unexpected PID after selection");
    }
    m_trackedPids.insert(pid);
    return ::media::Status::success();
}

::media::Status MediaTsPesProvenanceTimeline::configureSelectedPids(
    std::span<const std::uint16_t> pids,
    MediaTsUnexpectedElementaryPidPolicy unexpectedPidPolicy)
{
    if (m_selection) return invalid("PES provenance selected PIDs are already configured");
    if (pids.empty()) return invalid("PES provenance selected PIDs must not be empty");
    std::unordered_set<std::uint16_t> selected;
    for (const auto pid : pids) {
        if (!m_trackedPids.contains(pid)) {
            return invalid("PES provenance selected PID was not tracked during probe");
        }
        if (!selected.insert(pid).second) {
            return invalid("PES provenance selected PIDs must be unique");
        }
    }
    std::erase_if(m_ranges, [&selected](const Range& range) {
        return !selected.contains(range.pid);
    });
    auto knownPids = std::move(m_trackedPids);
    m_trackedPids = selected;
    m_selection = SelectionConfiguration{
        std::move(selected), std::move(knownPids), unexpectedPidPolicy};
    return ::media::Status::success();
}

::media::Status MediaTsPesProvenanceTimeline::validateObservedOffset(std::uint64_t byteOffset)
{
    if (!m_alignmentOrigin) m_alignmentOrigin = byteOffset;
    if (byteOffset < *m_alignmentOrigin ||
        (byteOffset - *m_alignmentOrigin) % PacketBytes != 0) {
        return invalid("PES provenance packet offset is not aligned to the MPEG-TS stride");
    }
    return ::media::Status::success();
}

MediaTsPesProvenanceTimeline::Range* MediaTsPesProvenanceTimeline::openRange(
    std::uint16_t pid)
{
    const auto it = std::find_if(m_ranges.rbegin(), m_ranges.rend(), [pid](const Range& range) {
        return range.pid == pid && !range.endByteOffset;
    });
    return it == m_ranges.rend() ? nullptr : &*it;
}

::media::Status MediaTsPesProvenanceTimeline::appendRange(Range range)
{
    auto* previous = openRange(range.pid);
    if (previous) {
        if (range.startByteOffset < previous->startByteOffset) {
            return invalid("PES provenance ranges must increase by PID");
        }
        if (range.startByteOffset == previous->startByteOffset) {
            *previous = std::move(range);
            return ::media::Status::success();
        }
    }
    evictSafeRanges();
    if (m_ranges.size() == m_capacity) {
        return invalid("PES provenance capacity exhausted before safe eviction");
    }
    previous = openRange(range.pid);
    if (previous) previous->endByteOffset = range.startByteOffset;
    m_ranges.push_back(std::move(range));
    return ::media::Status::success();
}

::media::Status MediaTsPesProvenanceTimeline::invalidate(
    std::uint64_t byteOffset,
    std::uint16_t pid)
{
    auto* current = openRange(pid);
    if (current && current->validity == MediaTsPesProvenanceValidity::Invalid) {
        return ::media::Status::success();
    }
    return appendRange(Range{byteOffset, std::nullopt, pid, byteOffset, std::nullopt,
                             MediaTsPesProvenanceValidity::Invalid});
}

bool MediaTsPesProvenanceTimeline::Range::incomplete() const noexcept
{
    return prefixBytes < PrefixSize || remaining != 0;
}

MediaTsPesProvenanceAnchor MediaTsPesProvenanceTimeline::Range::anchor() const noexcept
{
    if (incomplete())
        return {pid, startByteOffset, stateEvidenceByteOffset, std::nullopt,
                MediaTsPesProvenanceValidity::Invalid, std::nullopt};
    return {pid, startByteOffset, stateEvidenceByteOffset, originByteOffset, validity, originReceivedAtNs};
}

::media::Status MediaTsPesProvenanceTimeline::onPacket(
    const MediaTsPacketView& packet, std::int64_t receivedAtNs)
{
    if (auto aligned = validateObservedOffset(packet.byteOffset); !aligned) return aligned;
    if (m_lastPacketOffset && packet.byteOffset <= *m_lastPacketOffset)
        return invalid("PES provenance packet offsets must increase strictly");
    m_lastPacketOffset = packet.byteOffset;
    if (!m_trackedPids.contains(packet.pid) || packet.payloadSpan.empty())
        return ::media::Status::success();

    auto* range = openRange(packet.pid);
    if (packet.payloadUnitStart) {
        // Even a continuous counter cannot prove the previous PES was whole.
        // A zero length is open-ended and the next start normally closes it.
        if (range && range->validity == MediaTsPesProvenanceValidity::Valid && range->incomplete())
            range->invalidateAt(packet.byteOffset);
        auto appended = appendRange(Range{.startByteOffset = packet.byteOffset,
                                          .endByteOffset = std::nullopt,
                                          .pid = packet.pid,
                                          .stateEvidenceByteOffset = packet.byteOffset,
                                          .originByteOffset = packet.byteOffset,
                                          .validity = MediaTsPesProvenanceValidity::Valid,
                                          .originReceivedAtNs = receivedAtNs});
        if (!appended) return appended;
        range = openRange(packet.pid);
    }
    if (!range) return invalidate(packet.byteOffset, packet.pid);
    if (range->validity != MediaTsPesProvenanceValidity::Valid) return ::media::Status::success();

    // Both the start code and PES_packet_length can cross TS packet boundaries.
    auto payload = packet.payloadSpan;
    while (range->prefixBytes < PrefixSize && !payload.empty()) {
        if (range->prefixBytes < PesStartCode.size() && payload.front() != PesStartCode[range->prefixBytes]) {
            range->invalidateAt(packet.byteOffset);
            return ::media::Status::success();
        }
        if (range->prefixBytes >= LengthOffset)
            range->remaining = static_cast<std::uint16_t>((range->remaining << 8) | payload.front());
        ++range->prefixBytes;
        payload = payload.subspan(1);
    }
    if (range->prefixBytes < PrefixSize || !range->remaining)
        return ::media::Status::success();
    if (payload.size() > range->remaining) {
        range->invalidateAt(packet.byteOffset);
        return ::media::Status::success();
    }
    range->remaining -= static_cast<std::uint16_t>(payload.size());
    if (!range->remaining) {
        if (packet.byteOffset > (std::numeric_limits<std::uint64_t>::max)() - PacketBytes)
            return invalid("Completed PES position overflows the transport offset");
        range->endByteOffset = packet.byteOffset + PacketBytes;
    }
    return ::media::Status::success();
}

::media::Status MediaTsPesProvenanceTimeline::onContinuityEvent(
    const MediaTsContinuityEvent& event)
{
    if (!m_trackedPids.contains(event.pid)) return ::media::Status::success();
    auto aligned = validateObservedOffset(event.byteOffset);
    if (!aligned) return aligned;
    if (m_lastPacketOffset && event.byteOffset <= *m_lastPacketOffset) {
        return invalid("PES provenance continuity event regresses packet position");
    }
    auto* current = openRange(event.pid);
    if (!current) return ::media::Status::success();
    // A local loss must not overwrite an earlier program clock boundary.
    if (current->validity == MediaTsPesProvenanceValidity::Valid)
        current->invalidateAt(event.byteOffset);
    return ::media::Status::success();
}

::media::Status MediaTsPesProvenanceTimeline::replaySourceClockBoundaries(
    std::span<const std::uint64_t> byteOffsets)
{
    if (!m_selection) {
        return invalid("PES provenance boundary replay requires selected PIDs");
    }
    MediaTsPesProvenanceTimeline candidate = *this;
    std::optional<std::uint64_t> previous;
    for (const auto byteOffset : byteOffsets) {
        if (previous && byteOffset <= *previous) {
            return invalid("PES provenance replay boundaries must increase strictly");
        }
        auto aligned = candidate.validateObservedOffset(byteOffset);
        if (!aligned) return aligned;
        if (!candidate.m_lastPacketOffset || byteOffset > *candidate.m_lastPacketOffset) {
            return invalid("PES provenance replay boundary exceeds observed packets");
        }
        candidate.invalidateSelectedRangesAt(byteOffset);
        candidate.m_lastSourceClockBoundaryOffset = byteOffset;
        previous = byteOffset;
    }
    *this = std::move(candidate);
    return ::media::Status::success();
}

::media::Status MediaTsPesProvenanceTimeline::onSourceClockBoundary(
    std::uint64_t byteOffset)
{
    if (!m_selection) {
        return invalid("PES provenance source boundary requires selected PIDs");
    }
    auto aligned = validateObservedOffset(byteOffset);
    if (!aligned) return aligned;
    if ((m_lastPacketOffset && byteOffset <= *m_lastPacketOffset) ||
        (m_lastSourceClockBoundaryOffset &&
         byteOffset <= *m_lastSourceClockBoundaryOffset)) {
        return invalid("PES provenance source boundary offsets must increase strictly");
    }

    invalidateSelectedRangesAt(byteOffset);
    m_lastSourceClockBoundaryOffset = byteOffset;
    return ::media::Status::success();
}

void MediaTsPesProvenanceTimeline::invalidateSelectedRangesAt(std::uint64_t byteOffset) noexcept
{
    // Selection already removed unbound PIDs. A clock reset only cuts a PES
    // spanning this boundary. The next payload establishes its own range.
    for (auto& range : m_ranges) {
        if (range.startByteOffset < byteOffset &&
            (!range.endByteOffset || byteOffset < *range.endByteOffset))
            range.invalidateAt(byteOffset);
    }
}

::media::Result<MediaTsPesProvenanceAnchor> MediaTsPesProvenanceTimeline::resolveAnchor(
    std::uint64_t packetPosition,
    std::uint16_t pid) const
{
    if (!m_selection || !m_selection->selectedPids.contains(pid)) {
        return ::media::Result<MediaTsPesProvenanceAnchor>::failure(
            ::media::ErrorInfo::invalidArgument("PES provenance PID is not selected"));
    }
    if (!m_alignmentOrigin || packetPosition < *m_alignmentOrigin ||
        (packetPosition - *m_alignmentOrigin) % PacketBytes != 0) {
        return ::media::Result<MediaTsPesProvenanceAnchor>::failure(
            ::media::ErrorInfo::invalidArgument("PES provenance query is not packet aligned"));
    }
    if (!m_lastPacketOffset || packetPosition > *m_lastPacketOffset) {
        return ::media::Result<MediaTsPesProvenanceAnchor>::failure(
            ::media::ErrorInfo::notInitialized("PES provenance query exceeds observed input"));
    }
    if (m_queryHighWatermark && *m_queryHighWatermark > packetPosition &&
        *m_queryHighWatermark - packetPosition > m_maximumPositionRegressionBytes) {
        return ::media::Result<MediaTsPesProvenanceAnchor>::failure(
            ::media::ErrorInfo::invalidArgument("PES provenance query exceeds planned regression"));
    }
    const auto it = std::find_if(m_ranges.rbegin(), m_ranges.rend(),
        [packetPosition, pid](const Range& range) {
            return range.pid == pid && range.startByteOffset <= packetPosition &&
                   (!range.endByteOffset || packetPosition < *range.endByteOffset);
        });
    if (it == m_ranges.rend()) {
        return ::media::Result<MediaTsPesProvenanceAnchor>::failure(
            ::media::ErrorInfo::notInitialized("PES provenance range is unavailable"));
    }
    const auto anchor = it->anchor();
    if (!m_queryHighWatermark || packetPosition > *m_queryHighWatermark) {
        m_queryHighWatermark = packetPosition;
        evictSafeRanges();
    }
    return ::media::Result<MediaTsPesProvenanceAnchor>::success(
        anchor);
}

::media::Result<MediaTsPesProvenanceAnchor>
MediaTsPesProvenanceTimeline::stateForAnchor(
    const MediaTsPesProvenanceAnchor& anchor) const
{
    if (!m_selection || !m_selection->selectedPids.contains(anchor.pid)) {
        return ::media::Result<MediaTsPesProvenanceAnchor>::failure(
            ::media::ErrorInfo::invalidArgument(
                "PES provenance anchor PID is not selected"));
    }
    const auto range = std::find_if(
        m_ranges.rbegin(), m_ranges.rend(), [&anchor](const Range& item) {
            return item.pid == anchor.pid &&
                   item.startByteOffset == anchor.rangeByteOffset;
        });
    if (range == m_ranges.rend()) {
        return ::media::Result<MediaTsPesProvenanceAnchor>::failure(
            ::media::ErrorInfo::notInitialized(
                "PES provenance anchor record is unavailable"));
    }
    return ::media::Result<MediaTsPesProvenanceAnchor>::success(
        range->anchor());
}

void MediaTsPesProvenanceTimeline::evictSafeRanges() const
{
    if (!m_queryHighWatermark ||
        *m_queryHighWatermark < m_maximumPositionRegressionBytes) return;
    const auto earliestLegalPosition =
        *m_queryHighWatermark - m_maximumPositionRegressionBytes;
    std::erase_if(m_ranges, [earliestLegalPosition](const Range& range) {
        return range.endByteOffset && *range.endByteOffset <= earliestLegalPosition;
    });
}

} // namespace media::ffmpeg::graph
