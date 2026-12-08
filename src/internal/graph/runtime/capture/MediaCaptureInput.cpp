#include "internal/graph/runtime/capture/MediaCaptureInput.h"

#ifdef __linux__
#include "internal/graph/runtime/capture/RkHdmiCaptureSession.h"
#include "internal/graph/runtime/capture/V4l2VideoFrameAdapter.h"
#include <limits>
#endif

namespace media::ffmpeg::graph {
#ifdef __linux__
namespace {

class RkCaptureInput final : public MediaCaptureInput {
public:
    RkCaptureInput(std::unique_ptr<RkHdmiCaptureSession> device, MediaCaptureInputFacts facts)
        : m_device(std::move(device)), m_facts(facts) {}

    const MediaCaptureInputFacts& facts() const noexcept override { return m_facts; }

    Result<void> startVideo(std::uint32_t count) override
    {
        if (!m_device) return Result<void>::failure(ErrorInfo::invalidArgument("capture session already consumed"));
        auto buffers = V4l2CaptureBuffers::prepare(std::move(m_device), count);
        if (!buffers) return Result<void>::failure(buffers.error());
        if (buffers.value()->count() < count)
            return Result<void>::failure(ErrorInfo::allocationFailed("driver supplied fewer capture buffers than planned"));
        auto started = V4l2CaptureBuffers::start(std::move(buffers.value()));
        if (!started) return Result<void>::failure(started.error());
        m_pool = std::move(started.value());
        return Result<void>::success();
    }

    Result<FramePtr> readVideo() override
    {
        if (!m_pool) return Result<FramePtr>::failure(ErrorInfo::notInitialized("capture has not started"));
        auto frame = m_pool->dequeue();
        if (!frame) return Result<FramePtr>::failure(frame.error());
        return wrapV4l2PackedVideoFrame(std::move(frame.value()));
    }

private:
    std::unique_ptr<RkHdmiCaptureSession> m_device;
    MediaCaptureInputFacts m_facts;
    std::shared_ptr<V4l2CaptureBuffers> m_pool;
};

} // namespace
#endif

Result<std::unique_ptr<MediaCaptureInput>> MediaCaptureInput::open(const std::string& deviceId)
{
    using Opened = Result<std::unique_ptr<MediaCaptureInput>>;
#ifdef __linux__
    auto device = RkHdmiCaptureSession::open(deviceId);
    if (!device) return Opened::failure(device.error());
    const auto& signal = device.value()->video();
    const auto& t = signal.timings;
    if (t.interlaced || signal.layout.field != V4L2_FIELD_NONE)
        return Opened::failure(ErrorInfo::unsupported("capture requires progressive timing"));
    auto format = v4l2PackedPixelFormat(signal.layout.pixelformat);
    if (!format) return Opened::failure(format.error());
    const std::uint64_t columns = std::uint64_t(t.width) + t.hfrontporch + t.hsync + t.hbackporch;
    const std::uint64_t rows = std::uint64_t(t.height) + t.vfrontporch + t.vsync + t.vbackporch;
    constexpr auto limit = std::numeric_limits<int>::max();
    if (!columns || !rows || t.width > limit || t.height > limit ||
        t.pixelclock > INT64_MAX || columns > INT64_MAX / rows)
        return Opened::failure(ErrorInfo::unsupported("capture timing exceeds representable range"));
    AVRational rate{};
    av_reduce(&rate.num, &rate.den, t.pixelclock, columns * rows, limit);
    if (rate.num <= 0 || rate.den <= 0)
        return Opened::failure(ErrorInfo::unsupported("invalid HDMI capture cadence"));
    const auto& audio = device.value()->audio();
    std::optional<MediaCaptureAudioFacts> pcm;
    if (audio) {
        const unsigned channels = audio->pcm->channels();
        if (!channels || channels > limit)
            return Opened::failure(ErrorInfo::unsupported("invalid negotiated PCM channel count"));
        pcm = MediaCaptureAudioFacts{audio->sampleRate, static_cast<int>(channels), AV_SAMPLE_FMT_S16};
    }
    MediaCaptureInputFacts facts{static_cast<int>(t.width), static_cast<int>(t.height),
                                 format.value(), rate, v4l2CaptureTimeBase, pcm};
    return Opened::success(std::make_unique<RkCaptureInput>(std::move(device.value()), facts));
#else
    (void)deviceId;
    return Opened::failure(ErrorInfo::unsupported("no HDMI capture adapter is available on this platform"));
#endif
}

} // namespace media::ffmpeg::graph
