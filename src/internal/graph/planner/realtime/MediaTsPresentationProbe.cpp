#include "MediaTsPresentationProbe.h"
#include "MediaRealtimeTsInputPlanner.h"
#include "MediaVideoDecoderProbe.h"
#include "MediaVideoDecoderReplay.h"
#include "internal/graph/builder/codec/MediaVideoDecoderPlanOptionCodec.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoCanvasAdapter.h"
#include "internal/graph/runtime/ffmpeg/MediaVideoDecoderCodecApi.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include "internal/graph/utils/MediaVideoSurfaceFootprint.h"
#include <limits>

namespace media::ffmpeg::graph {
namespace {

class FirstFrame final : public MediaTsVideoPacketProbe {
public:
    explicit FirstFrame(const MediaPreparationControl& control) : m_control(control) {}

    Status begin(const FFmpegInputStreamSnapshot& video) override
    {
        if (!video.codecParametersComplete())
            return Status::failure(ErrorInfo::notInitialized("Missing TS video codec parameters"));
        m_source = &video; // Only used synchronously while the session owns the snapshot.
        return m_control.check("TS display probe");
    }

    Result<bool> observe(const AVPacket& packet, const MediaTsPacketDurationEvidence& duration) override;
    std::optional<MediaTsPresentationProbe> product;

private:
    Status open(const MediaTsPacketDurationEvidence& duration);

    const MediaPreparationControl& m_control;
    const FFmpegInputStreamSnapshot* m_source = nullptr;
    MediaInputVideoStreamInfo m_stream;
    MediaVideoSourceTiming m_timing;
    std::optional<MediaPresentationVideoPlan> m_selected;
    std::size_t m_limit = 0;
    std::optional<MediaVideoDecoderPreparationStoragePlan> m_capacity;
    std::optional<MediaPreparationStorageLease> m_storage;
    CodecResolverDecoderContextBuildResult m_decoder;
    std::shared_ptr<MediaVideoDecoderCodecApi> m_codec;
    FramePtr m_frame;
};

Status FirstFrame::open(const MediaTsPacketDurationEvidence& duration)
{
    auto stream = MediaRealtimeTsInputPlanner::videoStream(*m_source, duration);
    if (!stream) return Status::failure(stream.error());
    m_stream = std::move(stream).value();
    m_timing = MediaObservedVideoCadence{m_stream.frameRate};
    auto selected = MediaPresentationVideoPlanner::select(m_stream, m_timing);
    if (!selected) return Status::failure(selected.error());
    m_selected.emplace(std::move(selected).value());
    auto& plan = m_selected->video;
    if (!plan.decoder.outputFrame)
        return Status::failure(ErrorInfo::notInitialized("Missing TS hardware decoder output"));
    const auto& output = *plan.decoder.outputFrame;
    auto bytes = MediaVideoSurfaceFootprint::logicalBytes(
        output.size.width, output.size.height, output.surfacePixelFormat);
    if (!bytes) return Status::failure(bytes.error());
    if (bytes.value() > (std::numeric_limits<std::size_t>::max)())
        return Status::failure(ErrorInfo::invalidArgument("TS packet admission exceeds address space"));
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
        "TS display probe codec storage");
    if (!total) return Status::failure(total.error());
    total = MediaCheckedArithmetic::add(total.value(), m_capacity->softwareFrameBytes,
        "TS display probe frame storage");
    if (!total) return Status::failure(total.error());
    if (total.value() > (std::numeric_limits<std::size_t>::max)())
        return Status::failure(ErrorInfo::invalidArgument("TS decoder storage exceeds address space"));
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
        return Status::failure(ErrorInfo::allocationFailed("TS first frame probe"));
    return Status::success();
}

Result<bool> FirstFrame::observe(const AVPacket& packet, const MediaTsPacketDurationEvidence& duration)
{
    using Ready = Result<bool>;
    if (auto status = m_control.check("TS video first frame"); !status) return Ready::failure(status.error());
    if (!m_source || product || packet.stream_index != m_source->index)
        return Ready::failure(ErrorInfo::invalidArgument("Invalid TS probe stream or state"));
    if (!m_selected) {
        if (!(packet.flags & AV_PKT_FLAG_KEY)) return Ready::success(false);
        if (auto status = open(duration); !status) return Ready::failure(status.error());
    }
    if (packet.size <= 0 || static_cast<std::size_t>(packet.size) > m_limit)
        return Ready::failure(ErrorInfo::invalidArgument("TS probe packet exceeds planned payload"));
    // Each accepted packet is drained to EAGAIN or the first frame. No end-of-stream flush.
    const auto send = m_codec->sendPacket(m_decoder.context.get(), &packet);
    if (send < 0) return Ready::failure(m_decoder.context.get_deleter().callbackOwner->error(
        send, "TS display probe avcodec_send_packet"));
    const auto received = m_codec->receiveFrame(m_decoder.context.get(), m_frame.get());
    if (received == AVERROR(EAGAIN)) return Ready::success(false);
    if (received < 0) return Ready::failure(m_decoder.context.get_deleter().callbackOwner->error(
        received, "TS display probe avcodec_receive_frame"));
    auto& video = m_selected->video;
    if (auto status = MediaVideoDecoderProbe::validateFirstFrame(
            video, m_stream.sampleAspectRatio, m_decoder, *m_frame); !status)
        return Ready::failure(status.error());
    if (auto status = MediaVideoDecoderProbe::inspect(m_decoder, m_frame.get(), video, m_timing); !status)
        return Ready::failure(status.error());
    auto allocation = readMediaVideoCanvasAllocation(*m_frame);
    if (!allocation) return Ready::failure(allocation.error());
    auto format = MediaPresentationVideoPlanner::verifySurface(video, *m_frame, m_stream,
        {duration.timeBase.num, duration.timeBase.den}, m_selected->target, m_timing);
    if (!format) return Ready::failure(format.error());
    MediaVideoDecoderReplay replay{*m_storage, m_decoder, m_frame, *video.decoder.outputFrame,
        m_limit, *m_capacity, {}};
    auto prepared = replay.prepare(*m_source, video, m_control);
    if (!prepared) return Ready::failure(prepared.error());
    product.emplace(MediaTsPresentationProbe{{}, std::move(video), m_timing, std::move(prepared).value(),
        format.value(), allocation.value().surfaceBytes, m_limit});
    return Ready::success(true);
}

} // namespace

Result<MediaTsPresentationProbe> MediaTsPresentationProbe::prepare(
    const MediaRealtimeRtpTranscodeRequest& request, const MediaPreparationControl& control)
{
    using Probe = Result<MediaTsPresentationProbe>;
    FirstFrame probe(control);
    auto scan = MediaRealtimeInputPlanner::prepareMpegTs(request, nullptr, &probe);
    if (!scan) return Probe::failure(scan.error());
    if (!probe.product || !scan.value().selectedTsProgram || !scan.value().prepared.valid())
        return Probe::failure(ErrorInfo::notInitialized("Missing TS display preflight products"));
    probe.product->input = std::move(scan).value();
    return Probe::success(std::move(*probe.product));
}

} // namespace media::ffmpeg::graph
