#include "internal/graph/builder/segments/MediaAudioBranchSegmentBuilder.h"

#include "internal/graph/builder/segments/MediaAudioBranchOptionsMapper.h"
#include "internal/graph/builder/segments/MediaAudioEncodeBranchBuilder.h"
#include "internal/graph/builder/segments/MediaAudioPacketCopyBranchBuilder.h"

namespace media::ffmpeg::graph {
namespace {

::media::Result<MediaEncodedBranchEndpoints> buildPlannedAudioBranch(
    MediaGraph& graph,
    const MediaAudioBranchSegmentOptions& options)
{
    switch (options.plan.branchMode) {
    case MediaBranchMode::CopyPacket:
    {
        auto copy = MediaAudioPacketCopyBranchBuilder::build(
            graph, makeAudioPacketCopyBranchOptions(options));
        if (!copy) {
            return ::media::Result<MediaEncodedBranchEndpoints>::failure(
                copy.error());
        }
        return copy;
    }
    case MediaBranchMode::TranscodeFrame:
    {
        auto encode = MediaAudioEncodeBranchBuilder::build(
            graph, makeAudioEncodeBranchOptions(options));
        if (!encode) {
            return ::media::Result<MediaEncodedBranchEndpoints>::failure(
                encode.error());
        }
        return encode;
    }
    case MediaBranchMode::Drop:
        break;
    }

    return ::media::Result<MediaEncodedBranchEndpoints>::failure(
        ::media::ErrorInfo::unsupported("MediaAudioBranchSegmentBuilder unsupported audio branch mode"));
}

} // namespace

::media::Result<MediaEncodedBranchEndpoints>
MediaAudioBranchSegmentBuilder::build(
    MediaGraph& graph,
    const MediaAudioBranchSegmentOptions& options)
{
    if (!options.plan.enabled || options.plan.branchMode == MediaBranchMode::Drop) {
        return ::media::Result<MediaEncodedBranchEndpoints>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MediaAudioBranchSegmentBuilder requires an enabled audio branch"));
    }
    if (!options.normalizeInputPackets.has_value()) {
        return ::media::Result<MediaEncodedBranchEndpoints>::failure(
            ::media::ErrorInfo::invalidArgument("MediaAudioBranchSegmentBuilder requires explicit input packet normalization policy"));
    }
    if (!options.correctionMode || !options.lineageMode) {
        return ::media::Result<MediaEncodedBranchEndpoints>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MediaAudioBranchSegmentBuilder requires explicit correction and lineage modes"));
    }
    if (options.plan.branchMode == MediaBranchMode::CopyPacket &&
        (*options.correctionMode !=
             MediaAudioCorrectionExecutionMode::Disabled ||
         (*options.lineageMode !=
              MediaAudioLineageExecutionMode::LegacyPlainPacket &&
          *options.lineageMode !=
              MediaAudioLineageExecutionMode::SynchronizedReleasedAudio) ||
         options.lineageCapacity || options.encoderFifoRetention || options.correctionGeneration ||
         options.correctionLookaheadWindows || options.maximumResamplerOutputBlockSamples || options.syncGroup)) {
        return ::media::Result<MediaEncodedBranchEndpoints>::failure(
            ::media::ErrorInfo::invalidArgument(
                "audio packet copy requires disabled correction and a planned lineage mode"));
    }

    if (!options.formatSourceNode.isValid() || options.formatSourcePort.empty() ||
        (!options.frameSource.valid() && (!options.packetSourceNode.isValid() || options.packetSourcePort.empty())) ||
        options.queues.metadata == 0 || options.queues.packet == 0 ||
        options.queues.frame == 0) {
        return ::media::Result<MediaEncodedBranchEndpoints>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MediaAudioBranchSegmentBuilder requires planned source endpoints and queues"));
    }

    return buildPlannedAudioBranch(graph, options);
}

} // namespace media::ffmpeg::graph
