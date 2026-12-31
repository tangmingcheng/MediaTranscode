#include "internal/graph/nodes/video/MediaVideoFrameReadinessBinding.h"
#include "internal/graph/nodes/video/MediaVideoFrameReadinessPlanCodec.h"
#include "internal/graph/runtime/ffmpeg/FFmpegFrameView.h"
namespace media::ffmpeg::graph {
::media::Result<MediaVideoProducerFailureScope> MediaVideoFrameReadinessBinding::guard(const MediaNodeOptions* options)
{
    using Result = ::media::Result<MediaVideoProducerFailureScope>;
    auto plan = options ? MediaVideoFrameReadinessPlanCodec::decode(*options)
        : ::media::Result<std::optional<MediaVideoFrameProducerFacts>>::success(std::nullopt);
    if (!plan) return Result::failure(plan.error());
    return Result::success(MediaVideoProducerFailureScope(std::move(plan).value()));
}

::media::Result<MediaBufferRef> MediaVideoFrameReadinessBinding::publish(::media::ffmpeg::FramePtr frame,
    const MediaNodeOptions* options, const std::shared_ptr<MediaPreparationMemoryResource>& resource,
        std::shared_ptr<const MediaFfmpegPayloadReferences> consumedInputs,
        std::optional<std::int64_t> videoIngressNs)
{
    using Result = ::media::Result<MediaBufferRef>;
    auto plan = options ? MediaVideoFrameReadinessPlanCodec::decode(*options)
        : ::media::Result<std::optional<MediaVideoFrameProducerFacts>>::success(std::nullopt);
    if (!plan) return Result::failure(plan.error());
    MediaVideoProducerFailureScope failure(plan.value());
    std::optional<MediaVideoFrameReadiness> readiness;
    MediaLineageAllocationScope allocation{MediaRuntimeLineageAllocation{}};
    if (plan.value()) {
        if (!frame || !resource) return Result::failure(::media::ErrorInfo::notInitialized(
            "Planned readiness requires frame and reference budget"));
        auto ready = captureMediaVideoFrameReadiness(*frame, resource, *plan.value(), std::move(consumedInputs));
        if (!ready) return Result::failure(ready.error());
        failure.release();
        readiness.emplace(std::move(ready).value());
        allocation = MediaPreparedLineageAllocation{resource};
    }
    auto wrapped = FFmpegBufferFactory::wrapFrame(std::move(frame), MediaStreamKind::Video, std::move(allocation));
    if (!wrapped) return wrapped;
    auto* target = dynamic_cast<FFmpegFrameBuffer*>(wrapped.value().get());
    if (!target) return Result::failure(::media::ErrorInfo::internalError("Readiness frame wrapper is absent"));
    if (readiness) {
        auto bound = target->setReadiness(std::move(*readiness));
        if (!bound) return Result::failure(bound.error());
    }
    if (videoIngressNs) {
        auto bound = target->bindVideoIngress(*videoIngressNs);
        if (!bound) return Result::failure(bound.error());
    }
    return wrapped;
}
::media::Status MediaVideoFrameReadinessBinding::admitInput(const MediaBufferRef& buffer, const MediaNodeOptions* options)
{
    auto plan = options ? MediaVideoFrameReadinessPlanCodec::decode(*options)
        : ::media::Result<std::optional<MediaVideoFrameProducerFacts>>::success(std::nullopt);
    if (!plan) return ::media::Status::failure(plan.error());
    if (!plan.value()) return ::media::Status::success();
    const auto* frame = FFmpegFrameView::frame(buffer);
    if (!frame) return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Readiness input frame missing"));
    // The upstream publisher validated its own reference bound. This node's
    // producer describes its output, which may have a different allocation.
    const auto* ready = FFmpegFrameView::readiness(buffer);
    if (!ready) return ::media::Status::failure(::media::ErrorInfo::notInitialized("Planned filter input readiness missing"));
    return ready->waitBeforeConsumption(*plan.value());
}
}
