#include "MediaDemuxPresentationProbe.h"
#include "MediaVideoDecoderProbe.h"
#include "MediaVideoDecoderReplay.h"
#include "internal/graph/builder/codec/MediaVideoDecoderPlanOptionCodec.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoCanvasAdapter.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoDecoderCodecApi.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include "internal/graph/utils/MediaVideoSurfaceFootprint.h"
#include <limits>

namespace media::ffmpeg::graph {
Status MediaPresentationFirstFrame::open(const FFmpegInputStreamSnapshot& source,
    MediaInputVideoStreamInfo stream, MediaPacketIngressEvidence ingress)
{
    if (m_source || !source.codecParametersComplete() || source.index != stream.streamIndex ||
        source.time.timeBase.num <= 0 || source.time.timeBase.den <= 0)
        return Status::failure(ErrorInfo::invalidArgument("Invalid display probe stream"));
    m_source = &source;
    m_stream = std::move(stream);
    m_timing = MediaObservedVideoCadence{m_stream.frameRate};
    auto selected = MediaPresentationVideoPlanner::select(m_stream, m_timing, ingress);
    if (!selected) return Status::failure(selected.error());
    m_selected.emplace(std::move(selected).value());
    auto& plan = m_selected->video;
    if (!plan.decoder.outputFrame)
        return Status::failure(ErrorInfo::notInitialized("Missing demux hardware decoder output"));
    const auto& output = *plan.decoder.outputFrame;
    auto bytes = MediaVideoSurfaceFootprint::logicalBytes(
        output.size.width, output.size.height, output.surfacePixelFormat);
    if (!bytes) return Status::failure(bytes.error());
    if (bytes.value() > (std::numeric_limits<std::size_t>::max)())
        return Status::failure(ErrorInfo::invalidArgument("demux packet admission exceeds address space"));
    m_limit = static_cast<std::size_t>(bytes.value());
    auto options = MediaVideoDecoderPlanOptionCodec::encode(plan.decoder, std::nullopt);
    if (!options) return Status::failure(options.error());
    auto opened = CodecResolverDecoderContextBuilder::build({m_source->codec.parameters(),
        m_source->time, &options.value(), nullptr, plan.decoderLineagePropagation, m_control});
    if (!opened) return Status::failure(opened.error());
    m_decoder = std::move(opened).value();
    if (auto status = MediaVideoDecoderProbe::readRetention(m_decoder, plan, m_timing); !status)
        return status;
    auto capacity = MediaVideoDecoderPreparationStoragePlanner::plan(
        m_limit, *plan.decoder.preparedInputRetention, m_decoder, output);
    if (!capacity) return Status::failure(capacity.error());
    m_capacity.emplace(capacity.value());
    auto total = MediaCheckedArithmetic::add(m_capacity->packetBytes, m_capacity->ownerBytes,
        "demux display probe codec storage");
    if (!total) return Status::failure(total.error());
    total = MediaCheckedArithmetic::add(total.value(), m_capacity->softwareFrameBytes,
        "demux display probe frame storage");
    if (!total) return Status::failure(total.error());
    if (total.value() > (std::numeric_limits<std::size_t>::max)())
        return Status::failure(ErrorInfo::invalidArgument("demux decoder storage exceeds address space"));
    const auto size = static_cast<std::size_t>(total.value());
    auto budget = MediaPreparationStorageBudget::create(size,
        MediaStandalonePreparationStorage{}, MediaStorageReleaseUnobserved{});
    if (!budget) return Status::failure(budget.error());
    auto lease = budget.value()->reserve(size, MediaStorageAdmission::RequiredAllocation);
    if (!lease) return Status::failure(lease.error());
    m_storage.emplace(std::move(lease).value());
    m_codec = makeMediaVideoDecoderCodecApi();
    m_frame = ::media::ffmpeg::makeFrame();
    if (!m_codec || !m_frame)
        return Status::failure(ErrorInfo::allocationFailed("demux first frame probe"));
    return Status::success();
}

Result<bool> MediaPresentationFirstFrame::observe(const AVPacket& packet)
{
    using Ready = Result<bool>;
    if (auto status = m_control.check("Display video first frame"); !status) return Ready::failure(status.error());
    if (!m_source || !m_selected || product || packet.stream_index != m_source->index)
        return Ready::failure(ErrorInfo::invalidArgument("Invalid display probe stream or state"));
    if (packet.size <= 0 || static_cast<std::size_t>(packet.size) > m_limit)
        return Ready::failure(ErrorInfo::invalidArgument("demux probe packet exceeds planned payload"));
    // Each accepted packet is drained to EAGAIN or the first frame. No end-of-stream flush.
    const auto send = m_codec->sendPacket(m_decoder.context.get(), &packet);
    if (send < 0) return Ready::failure(m_decoder.context.get_deleter().callbackOwner->error(
        send, "demux display probe avcodec_send_packet"));
    const auto received = m_codec->receiveFrame(m_decoder.context.get(), m_frame.get());
    if (received == AVERROR(EAGAIN)) return Ready::success(false);
    if (received < 0) return Ready::failure(m_decoder.context.get_deleter().callbackOwner->error(
        received, "demux display probe avcodec_receive_frame"));
    auto& video = m_selected->video;
    if (auto status = MediaVideoDecoderProbe::validateFirstFrame(
            video, m_stream.sampleAspectRatio, m_decoder, *m_frame); !status)
        return Ready::failure(status.error());
    if (auto status = MediaVideoDecoderProbe::inspect(m_decoder, m_frame.get(), video, m_timing); !status)
        return Ready::failure(status.error());
    auto allocation = readMediaVideoCanvasAllocation(*m_frame);
    if (!allocation) return Ready::failure(allocation.error());
    auto format = MediaPresentationVideoPlanner::verifySurface(video, *m_frame, m_stream,
        {m_source->time.timeBase.num, m_source->time.timeBase.den}, m_selected->target, m_timing);
    if (!format) return Ready::failure(format.error());
    MediaVideoDecoderReplay replay{*m_storage, m_decoder, m_frame, *video.decoder.outputFrame,
        m_limit, *m_capacity, {}};
    auto prepared = replay.prepare(*m_source, video, m_control);
    if (!prepared) return Ready::failure(prepared.error());
    product.emplace(MediaDemuxPresentationProbe{{}, std::move(video), m_timing, std::move(prepared).value(),
        format.value(), allocation.value().surfaceBytes, m_limit});
    return Ready::success(true);
}

} // namespace media::ffmpeg::graph
