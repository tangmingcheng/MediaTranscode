#include "internal/graph/builder/codec/MediaDecoderInputRetentionOptionCodec.h"
#include "MediaVideoDecoderReplay.h"
#include "internal/graph/builder/codec/MediaVideoDecoderPlanOptionCodec.h"
#include "internal/graph/planner/capability/MediaDecoderInputRetentionAdapter.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include <new>

namespace media::ffmpeg::graph {

::media::Status MediaVideoDecoderReplay::restart(
    const FFmpegInputStreamSnapshot& source,
    const MediaVideoSourcePlan& plan, const MediaPreparationControl& control)
try {
    if (auto status = control.check("video decoder replay preparation"); !status) return status;
    if (!decoder.context || !storage || !source.codecParametersComplete() ||
        !plan.decoder.outputFrame || !plan.decoder.preparedInputRetention)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Video replay requires the admitted decoder, source and retention plan"));
    auto options = MediaVideoDecoderPlanOptionCodec::encode(plan.decoder, std::nullopt);
    if (!options) return ::media::Status::failure(options.error());
    const auto facts = std::move(decoder.runtimeFacts);
    const auto threads = decoder.context->thread_count;
    const auto threadType = decoder.context->active_thread_type;
    const auto timeBase = decoder.context->pkt_timebase;
#if defined(AV_CODEC_FLAG_COPY_OPAQUE)
    const auto copyOpaque = decoder.context->flags & AV_CODEC_FLAG_COPY_OPAQUE;
#endif
    auto device = std::move(decoder.hardwareDevice);
    // Retain only the device, not a frame pool or codec-internal output queue.
    // The evidence lease outlives both the old context and a failed replacement.
    firstFrame.reset();
    decoder = {};
    if (releaseProbe) releaseProbe();
    if (auto status = control.check("video decoder reopening"); !status) return status;
    auto replacement = CodecResolverDecoderContextBuilder::build({source.codec.parameters(),
        source.time, &options.value(), device.get(), plan.decoderLineagePropagation, control});
    if (!replacement) return ::media::Status::failure(replacement.error());
    auto& reopened = replacement.value();
    const auto& context = *reopened.context;
    if (reopened.runtimeFacts.decoderName != facts.decoderName ||
        reopened.runtimeFacts.hardwareAccelerationFlags != facts.hardwareAccelerationFlags ||
        reopened.runtimeFacts.suppliedHardwareFramesContext != facts.suppliedHardwareFramesContext ||
        context.thread_count != threads || context.active_thread_type != threadType ||
        context.pkt_timebase.num != timeBase.num || context.pkt_timebase.den != timeBase.den ||
        static_cast<bool>(reopened.hardwareDevice) != static_cast<bool>(device) ||
        (device && reopened.hardwareDevice->data != device->data)
#if defined(AV_CODEC_FLAG_COPY_OPAQUE)
        || (context.flags & AV_CODEC_FLAG_COPY_OPAQUE) != copyOpaque
#endif
        )
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Reopened video decoder differs from its prepared execution facts"));
    auto retention = MediaDecoderInputRetentionAdapter::readAfterOpen(context, plan.decoder.hwaccelName);
    if (!retention) return ::media::Status::failure(::media::ErrorInfo::unsupported(
        "Reopened video decoder has no authoritative input retention"));
    if (auto status = MediaDecoderInputRetentionOptionCodec::validateOpened(context, options.value()); !status)
        return status;
    auto reopenedStorage = MediaVideoDecoderPreparationStoragePlanner::plan(
        maximumAccessUnitBytes, *retention, reopened, frameContract);
    if (!reopenedStorage) return ::media::Status::failure(reopenedStorage.error());
    if (reopenedStorage.value().packetBytes > decoderStorage.packetBytes ||
        reopenedStorage.value().ownerBytes > decoderStorage.ownerBytes ||
        reopenedStorage.value().softwareFrameBytes > decoderStorage.softwareFrameBytes)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Reopened video decoder exceeds its admitted preparation storage"));
    if (auto status = control.check("video decoder replay handoff"); !status) return status;
    decoder = std::move(reopened);
    mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
        "video_decoder_replay stage=reopened decoder=" + facts.decoderName +
        " source_stream=" + std::to_string(source.index) +
        " prior_context_destroyed=1 same_device=1 packet_bytes=" +
        std::to_string(reopenedStorage.value().packetBytes) + " owner_bytes=" +
        std::to_string(reopenedStorage.value().ownerBytes));
    return ::media::Status::success();
} catch (const std::bad_alloc&) {
    return ::media::Status::failure(::media::ErrorInfo::allocationFailed(
        "video decoder replay preparation allocation failed"));
}

::media::Result<std::shared_ptr<MediaPreparedVideoDecoder>>
MediaVideoDecoderReplay::prepare(
    const FFmpegInputStreamSnapshot& source, const MediaVideoSourcePlan& plan,
    const MediaPreparationControl& control)
{
    using Result = ::media::Result<std::shared_ptr<MediaPreparedVideoDecoder>>;
    if (!firstFrame)
        return Result::failure(::media::ErrorInfo::invalidArgument(
            "Video replay handoff requires validated first-frame evidence"));
    if (auto status = restart(source, plan, control); !status)
        return Result::failure(status.error());
    return MediaPreparedVideoDecoder::create(std::move(decoder),
        std::move(storage), source, frameContract);
}

} // namespace media::ffmpeg::graph
