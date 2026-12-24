#include "internal/graph/builder/segments/MediaOutputSegmentBuilder.h"

#include "internal/graph/builder/MediaGraphBuildSupport.h"
#include "internal/graph/builder/segments/MediaProjectMpegTsMuxSegmentBuilder.h"

namespace media::ffmpeg::graph {
namespace {

const char* boolOption(bool value) noexcept
{
    return value ? "1" : "0";
}

} // namespace

::media::Result<FileOutputSegment> MediaOutputSegmentBuilder::buildFileMuxOutput(
    MediaGraph& graph,
    const FileOutputSegmentOptions& options)
{
    constexpr const char* owner = "MediaOutputSegmentBuilder";
    if (options.outputUrl.empty()) {
        return ::media::Result<FileOutputSegment>::failure(
            ::media::ErrorInfo::invalidArgument("MediaOutputSegmentBuilder requires outputUrl"));
    }
    if (options.resourceEdge.queuePolicy.capacity == 0) {
        return ::media::Result<FileOutputSegment>::failure(
            ::media::ErrorInfo::invalidArgument("MediaOutputSegmentBuilder metadata queue capacity must be greater than 0"));
    }
    if (!options.muxSessionKind) {
        return ::media::Result<FileOutputSegment>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MediaOutputSegmentBuilder requires muxSessionKind"));
    }
    if (!options.outputResourceKind) {
        return ::media::Result<FileOutputSegment>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MediaOutputSegmentBuilder requires outputResourceKind"));
    }
    if (!options.expectVideo && !options.expectAudio) {
        return ::media::Result<FileOutputSegment>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MediaOutputSegmentBuilder requires at least one mux stream"));
    }
    auto sessionKind = mediaMuxSessionKindOptionValue(*options.muxSessionKind);
    if (!sessionKind) {
        return ::media::Result<FileOutputSegment>::failure(sessionKind.error());
    }
    auto resourceKind = mediaOutputResourceKindOptionValue(
        *options.outputResourceKind);
    if (!resourceKind) {
        return ::media::Result<FileOutputSegment>::failure(resourceKind.error());
    }
    const bool ffmpegPair =
        *options.outputResourceKind == MediaOutputResourceKind::FFmpegFormatContext &&
        *options.muxSessionKind == MediaMuxSessionKind::FFmpegFile;
    const bool projectPair =
        *options.outputResourceKind == MediaOutputResourceKind::ByteSink &&
        *options.muxSessionKind == MediaMuxSessionKind::ProjectMpegTs;
    if (!ffmpegPair && !projectPair) {
        return ::media::Result<FileOutputSegment>::failure(
            ::media::ErrorInfo::invalidArgument(
                "MediaOutputSegmentBuilder output resource and mux session kinds conflict"));
    }
    const MediaPayloadKind resourcePayload = ffmpegPair
        ? MediaPayloadKind::FormatContext
        : MediaPayloadKind::OutputByteSink;
    const MediaPayloadKind codecPayload = ffmpegPair
        ? MediaPayloadKind::Unknown
        : MediaPayloadKind::CodecContext;
    const MediaPayloadKind packetPayload = ffmpegPair
        ? MediaPayloadKind::Packet
        : MediaPayloadKind::TsAccessUnit;
    FileOutputSegment segment;
    segment.fileOutput = graph.addNode(MediaNodeKind::FileOutput,
                                       options.prefix + ".output",
                                       "File output segment");
    if (projectPair) {
        auto mux = MediaProjectMpegTsMuxSegmentBuilder::build(
            graph,
            MediaProjectMpegTsMuxSegmentOptions{
                options.prefix,
                options.expectVideo,
                options.expectAudio,
                *options.muxSessionKind,
                true, false});
        if (!mux) {
            return ::media::Result<FileOutputSegment>::failure(
                mux.error());
        }
        segment.mux = mux.value();
    } else {
        segment.mux = graph.addNode(
            MediaNodeKind::FileMux,
            options.prefix + ".mux",
            "File mux segment");
    }

    if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(graph, owner, segment.fileOutput, "url", options.outputUrl); !status) {
        return ::media::Result<FileOutputSegment>::failure(status.error());
    }
    if (!options.outputFormat.empty()) {
        if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(graph, owner, segment.fileOutput, "format", options.outputFormat); !status) {
            return ::media::Result<FileOutputSegment>::failure(status.error());
        }
    }
    if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(
            graph,
            owner,
            segment.fileOutput,
            MediaTranscodeOptionKey::OutputResourceKind,
            resourceKind.value()); !status) {
        return ::media::Result<FileOutputSegment>::failure(status.error());
    }
    if (!projectPair) {
        if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(
                graph, owner, segment.mux,
                MediaTranscodeOptionKey::MuxExpectVideo,
                boolOption(options.expectVideo)); !status) {
            return ::media::Result<FileOutputSegment>::failure(
                status.error());
        }
        if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(
                graph, owner, segment.mux,
                MediaTranscodeOptionKey::MuxSessionKind,
                sessionKind.value()); !status) {
            return ::media::Result<FileOutputSegment>::failure(
                status.error());
        }
        if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(
                graph, owner, segment.mux,
                MediaTranscodeOptionKey::MuxExpectAudio,
                boolOption(options.expectAudio)); !status) {
            return ::media::Result<FileOutputSegment>::failure(
                status.error());
        }
    }

    if (auto status = MediaGraphBuildSupport::addOutputPortChecked(graph,
                                                                   owner,
                                                                   segment.fileOutput,
                                                                   "resource",
                                                                   MediaStreamKind::Metadata,
                                                                   MediaEdgeKind::Metadata,
                                                                   resourcePayload,
                                                                   true,
                                                                   false); !status) {
        return ::media::Result<FileOutputSegment>::failure(status.error());
    }

    if (!projectPair) {
        if (auto status = MediaGraphBuildSupport::addInputPortChecked(graph,
                                                                  owner,
                                                                  segment.mux,
                                                                  "resource",
                                                                  MediaStreamKind::Metadata,
                                                                  MediaEdgeKind::Metadata,
                                                                  resourcePayload,
                                                                  true,
                                                                  false); !status) {
            return ::media::Result<FileOutputSegment>::failure(status.error());
        }
        if (auto status = MediaGraphBuildSupport::addInputPortChecked(graph,
                                                                  owner,
                                                                  segment.mux,
                                                                  "codec",
                                                                  MediaStreamKind::Any,
                                                                  MediaEdgeKind::Metadata,
                                                                  codecPayload,
                                                                  true,
                                                                  true); !status) {
            return ::media::Result<FileOutputSegment>::failure(status.error());
        }
        if (auto status = MediaGraphBuildSupport::addInputPortChecked(graph,
                                                                  owner,
                                                                  segment.mux,
                                                                  "packet",
                                                                  MediaStreamKind::Any,
                                                                  MediaEdgeKind::EncodedPacket,
                                                                  packetPayload,
                                                                  true,
                                                                  true); !status) {
            return ::media::Result<FileOutputSegment>::failure(status.error());
        }
    }

    if (auto status = MediaGraphBuildSupport::connectChecked(graph,
                                                            owner,
                                                            segment.fileOutput,
                                                            "resource",
                                                            segment.mux,
                                                            "resource",
                                                            options.prefix + ".output.resource -> mux.resource",
                                                            options.resourceEdge); !status) {
        return ::media::Result<FileOutputSegment>::failure(status.error());
    }

    return ::media::Result<FileOutputSegment>::success(segment);
}

::media::Result<FileOutputSegment> MediaOutputSegmentBuilder::buildRtspPublication(
    MediaGraph& graph, const std::string& prefix, const MediaRtspPublicationPlan& publication,
    const MediaEncodedBranchEndpoints& video, const MediaEncodedBranchEndpoints* audio,
    const MediaRealtimeEdgePolicySet& edges)
{
    FileOutputSegmentOptions output;
    output.prefix = prefix + ".rtsp_output";
    output.outputUrl = publication.url;
    output.outputFormat = "rtsp";
    output.outputResourceKind = MediaOutputResourceKind::FFmpegFormatContext;
    output.muxSessionKind = MediaMuxSessionKind::FFmpegFile;
    output.expectVideo = true;
    output.expectAudio = audio != nullptr;
    output.resourceEdge = edges.metadata;
    auto segment = buildFileMuxOutput(graph, output);
    if (!segment) return segment;
    if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(graph, output.prefix, segment.value().fileOutput,
            "rtsp_transport", publication.transportName()); !status)
        return ::media::Result<FileOutputSegment>::failure(status.error());
    const auto mux = segment.value().mux;
    if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(graph, output.prefix, mux,
            "rtsp_recovery_io_ns", std::to_string(publication.recoveryIoBudgetNs)); !status)
        return ::media::Result<FileOutputSegment>::failure(status.error());
    if (auto status = MediaGraphBuildSupport::setNodeOptionChecked(graph, output.prefix, mux,
            "rtsp_transport", publication.transportName()); !status)
        return ::media::Result<FileOutputSegment>::failure(status.error());
    auto connected = connectTrack(graph, mux, video, output.prefix + ".video", edges.metadata, edges.videoMux);
    if (connected && audio)
        connected = connectTrack(graph, mux, *audio, output.prefix + ".audio", edges.metadata, edges.audioMux);
    if (!connected) return ::media::Result<FileOutputSegment>::failure(connected.error());
    return segment;
}

::media::Status MediaOutputSegmentBuilder::connectTrack(
    MediaGraph& graph, MediaNodeId mux, const MediaEncodedBranchEndpoints& track,
    const std::string& label, const MediaEdgePolicy& metadata, const MediaEdgePolicy& packets)
{
    constexpr const char* owner = "MediaOutputSegmentBuilder";
    auto codec = MediaGraphBuildSupport::connectChecked(graph, owner, track.codec.node,
        track.codec.port, mux, "codec", label + ".codec -> mux.codec", metadata);
    if (!codec) return ::media::Status::failure(codec.error());
    auto packet = MediaGraphBuildSupport::connectChecked(graph, owner, track.packet.node,
        track.packet.port, mux, "packet", label + ".packet -> mux.packet", packets);
    return packet ? ::media::Status::success() : ::media::Status::failure(packet.error());
}

} // namespace media::ffmpeg::graph
