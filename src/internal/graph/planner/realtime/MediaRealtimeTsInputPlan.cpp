#include "MediaRealtimeInputPlanningProducts.h"
#include "internal/graph/protocol/mpegts/MediaTsProgramContractValidator.h"

#include <limits>
#include <type_traits>
#include <utility>

namespace media::ffmpeg::graph {

MediaRealtimeTsInputPolicy::MediaRealtimeTsInputPolicy(
    std::size_t selectedPacketSize,
    std::size_t selectedAvioBufferBytes,
    std::size_t selectedEvidenceTimelineCapacity,
    std::uint64_t selectedMaximumPacketPositionRegressionBytes,
    std::size_t selectedPesProvenanceCapacity,
    MediaTsPacketOriginPolicy selectedPacketOriginPolicy) noexcept
    : packetSize(selectedPacketSize),
      avioBufferBytes(selectedAvioBufferBytes),
      evidenceTimelineCapacity(selectedEvidenceTimelineCapacity),
      maximumPacketPositionRegressionBytes(
          selectedMaximumPacketPositionRegressionBytes),
      pesProvenanceCapacity(selectedPesProvenanceCapacity),
      packetOriginPolicy(selectedPacketOriginPolicy)
{
}

::media::Result<MediaRealtimeTsInputPolicy> MediaRealtimeTsInputPolicy::create(
    std::size_t packetSize,
    std::uint64_t probeWindowBytes,
    std::uint64_t maximumPacketPositionRegressionBytes,
    std::size_t evidenceTimelineCapacity,
    std::size_t selectedStreamCount)
{
    auto minimum = minimumEvidenceCapacity(
        packetSize, probeWindowBytes, maximumPacketPositionRegressionBytes);
    if (!minimum) {
        return ::media::Result<MediaRealtimeTsInputPolicy>::failure(minimum.error());
    }
    if (evidenceTimelineCapacity < minimum.value()) {
        return ::media::Result<MediaRealtimeTsInputPolicy>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS evidence capacity is below worst-case requirement"));
    }
    if (selectedStreamCount == 0 || selectedStreamCount > 2) {
        return ::media::Result<MediaRealtimeTsInputPolicy>::failure(
            ::media::ErrorInfo::invalidArgument("invalid MPEG-TS selected stream count"));
    }
    return ::media::Result<MediaRealtimeTsInputPolicy>::success(
        MediaRealtimeTsInputPolicy(
            packetSize, 65'535,
            evidenceTimelineCapacity,
            maximumPacketPositionRegressionBytes,
            static_cast<std::size_t>(
                (probeWindowBytes + packetSize - 1) / packetSize) +
                selectedStreamCount,
            MediaTsPacketOriginPolicy::PerStreamPesCarry));
}

::media::Result<std::size_t> MediaRealtimeTsInputPolicy::minimumEvidenceCapacity(
    std::size_t packetSize,
    std::uint64_t probeWindowBytes,
    std::uint64_t maximumPacketPositionRegressionBytes)
{
    if (packetSize != 188 || probeWindowBytes == 0 ||
        maximumPacketPositionRegressionBytes == 0) {
        return ::media::Result<std::size_t>::failure(
            ::media::ErrorInfo::invalidArgument("invalid MPEG-TS input evidence policy"));
    }
    const auto packetCount = [packetSize](std::uint64_t bytes)
        -> std::optional<std::uint64_t> {
        const auto stride = static_cast<std::uint64_t>(packetSize);
        if (bytes > std::numeric_limits<std::uint64_t>::max() - (stride - 1)) {
            return std::nullopt;
        }
        return (bytes + stride - 1) / stride;
    };
    const auto probePackets = packetCount(probeWindowBytes);
    const auto rollbackPackets = packetCount(maximumPacketPositionRegressionBytes);
    if (!probePackets || !rollbackPackets ||
        *probePackets > std::numeric_limits<std::uint64_t>::max() - *rollbackPackets) {
        return ::media::Result<std::size_t>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS evidence capacity arithmetic overflow"));
    }
    const std::uint64_t retainedPackets = *probePackets + *rollbackPackets;
    constexpr std::uint64_t CheckpointsPerPacket = 2;
    constexpr std::uint64_t PredecessorCheckpoint = 1;
    if (retainedPackets >
        (std::numeric_limits<std::uint64_t>::max() - PredecessorCheckpoint) /
            CheckpointsPerPacket) {
        return ::media::Result<std::size_t>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MPEG-TS evidence checkpoint multiplication overflow"));
    }
    const std::uint64_t required =
        retainedPackets * CheckpointsPerPacket + PredecessorCheckpoint;
    if (required > (std::numeric_limits<std::size_t>::max)()) {
        return ::media::Result<std::size_t>::failure(
            ::media::ErrorInfo::invalidArgument("MPEG-TS evidence capacity exceeds platform size"));
    }
    return ::media::Result<std::size_t>::success(static_cast<std::size_t>(required));
}

MediaRealtimeTsInputPlan::MediaRealtimeTsInputPlan(
    MediaRealtimeTsInputPolicy policy,
    MediaTsSelectedProgramPlan selected,
    std::int64_t selectedMaximumPcrGap27Mhz,
    Retention selectedRetention,
    std::uint64_t selectedInitialSourceGeneration,
    std::uint64_t selectedInitialRawTransportGeneration) noexcept
    : packetSize(policy.packetSize),
      evidenceTimelineCapacity(policy.evidenceTimelineCapacity),
      maximumPacketPositionRegressionBytes(
          policy.maximumPacketPositionRegressionBytes),
      pesProvenanceCapacity(policy.pesProvenanceCapacity),
      selectedProgram(std::move(selected)),
      maximumPcrGap27Mhz(selectedMaximumPcrGap27Mhz),
      projectionCapacity(evidenceTimelineCapacity),
      retention(std::move(selectedRetention)),
      initialSourceGeneration(selectedInitialSourceGeneration),
      initialRawTransportGeneration(selectedInitialRawTransportGeneration)
{
}

::media::Result<MediaRealtimeTsInputPlan> MediaRealtimeTsInputPlan::create(
    MediaRealtimeTsInputPolicy policy,
    MediaTsSelectedProgramPlan selectedProgram,
    std::int64_t maximumPcrGap27Mhz,
    Retention retention,
    std::uint64_t initialSourceGeneration,
    std::uint64_t initialRawTransportGeneration)
{
    MediaRealtimeTsInputPlan plan(
        std::move(policy), std::move(selectedProgram), maximumPcrGap27Mhz,
        std::move(retention), initialSourceGeneration,
        initialRawTransportGeneration);
    if (auto status = plan.validateProduct(); !status) {
        return ::media::Result<MediaRealtimeTsInputPlan>::failure(
            status.error());
    }
    return ::media::Result<MediaRealtimeTsInputPlan>::success(std::move(plan));
}

::media::Status MediaRealtimeTsInputPlan::validateProduct() const
{
    const bool audioVideoProgram = std::holds_alternative<
        MediaTsAudioVideoSelectedProgramPlan>(selectedProgram);
    const bool audioVideoRetention = std::holds_alternative<
        AudioVideoRetention>(retention);
    const bool retentionValid = audioVideoProgram == audioVideoRetention &&
        std::visit(
            [](const auto& selected) {
                using SelectedRetention = std::decay_t<decltype(selected)>;
                const bool videoValid = selected.videoPacketCapacity > 0 &&
                    selected.videoByteCapacity > 0 &&
                    selected.maximumVideoPacketBytes > 0 &&
                    selected.maximumVideoPacketBytes <=
                        selected.videoByteCapacity;
                if constexpr (std::is_same_v<
                                  SelectedRetention,
                                  AudioVideoRetention>) {
                    return videoValid &&
                        selected.audioPacketCapacity > 0 &&
                        selected.audioByteCapacity > 0 &&
                        selected.maximumAudioPacketBytes > 0 &&
                        selected.maximumAudioPacketBytes <=
                            selected.audioByteCapacity;
                }
                return videoValid;
            },
            retention);
    if (packetSize != 188 || evidenceTimelineCapacity == 0 ||
        maximumPacketPositionRegressionBytes == 0 ||
        pesProvenanceCapacity == 0 ||
        !MediaTsProgramContractValidator::validateSelectedProgram(
            selectedProgram) ||
        maximumPcrGap27Mhz <= 0 || projectionCapacity == 0 ||
        !retentionValid) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "invalid complete MPEG-TS input plan"));
    }
    return ::media::Status::success();
}

} // namespace media::ffmpeg::graph
