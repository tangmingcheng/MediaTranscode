#include "internal/graph/runtime/capture/RkHdmiCaptureAdapter.h"

#ifdef __linux__
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/capture/RkHdmiCaptureSession.h"
#include "internal/graph/runtime/capture/V4l2VideoFrameAdapter.h"
#include <limits>

namespace media::ffmpeg::graph {
namespace {

class RkCaptureInput final : public MediaCaptureInput {
public:
    RkCaptureInput(std::unique_ptr<RkHdmiCaptureSession> device, MediaCaptureInputFacts facts,
                   std::optional<RkHdmiAudioSource> audio, std::int64_t videoDuration)
        : m_device(std::move(device)), m_facts(facts), m_audio(std::move(audio)), m_videoDuration(videoDuration) {}

    ~RkCaptureInput() override
    {
        if (m_pool) m_pool->stopStreaming();
    }

    const MediaCaptureInputFacts& facts() const noexcept override { return m_facts; }

    Result<void> startVideo(std::uint32_t count) override
    {
        if (!m_device) return Result<void>::failure(ErrorInfo::invalidArgument("capture session already consumed"));
        auto buffers = V4l2CaptureBuffers::prepare(std::move(m_device), count);
        if (!buffers) return Result<void>::failure(buffers.error());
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
        const auto sequence = frame.value()->sequence();
        auto wrapped = wrapV4l2PackedVideoFrame(std::move(frame.value()));
        if (!wrapped) return wrapped;
        m_lastPts = wrapped.value()->pts;
        if (!m_previousSequence) m_firstPts = m_lastPts;
        if (m_previousSequence && sequence != static_cast<std::uint32_t>(*m_previousSequence + 1U))
            ++m_sequenceBreaks;
        m_previousSequence = sequence;
        ++m_dequeued;
        wrapped.value()->duration = m_videoDuration;
        return wrapped;
    }

    Result<void> stop() override
    {
        m_audio.reset();
        const int error = m_pool ? m_pool->stopStreaming() : 0;
        if (m_previousSequence)
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::Summary, MediaGraphDiagnosticPhase::RuntimeNode,
                "HDMI capture dequeued=" + std::to_string(m_dequeued) +
                " pool_slots=" + std::to_string(m_pool->count()) +
                " peak_leased_slots=" + std::to_string(m_pool->peakLeasedSlots()) +
                " v4l2_sequence_discontinuities=" + std::to_string(m_sequenceBreaks) +
                " last_sequence=" + std::to_string(*m_previousSequence) +
                " first_pts_us=" + std::to_string(m_firstPts) + " last_pts_us=" + std::to_string(m_lastPts));
        if (error) return Result<void>::failure(ErrorInfo::ioFailure("HDMI VIDIOC_STREAMOFF", error));
        return Result<void>::success();
    }

    Result<void> startAudio() override
    {
        if (!m_audio) return Result<void>::failure(ErrorInfo::notInitialized("capture has no audio stream"));
        return m_audio->pcm->start();
    }

    Result<FramePtr> readAudio(int maxSamples) override
    {
        if (!m_audio) return Result<FramePtr>::failure(ErrorInfo::notInitialized("capture has no audio stream"));
        return m_audio->pcm->read(maxSamples);
    }

private:
    std::unique_ptr<RkHdmiCaptureSession> m_device;
    MediaCaptureInputFacts m_facts;
    std::optional<RkHdmiAudioSource> m_audio;
    std::int64_t m_videoDuration;
    std::optional<std::uint32_t> m_previousSequence;
    std::int64_t m_firstPts{};
    std::int64_t m_lastPts{};
    std::uint64_t m_dequeued{};
    std::uint64_t m_sequenceBreaks{};
    std::shared_ptr<V4l2CaptureBuffers> m_pool;
};

} // namespace

Result<std::unique_ptr<MediaCaptureInput>> openRkHdmiCapture(const std::string& deviceId)
{
    using Opened = Result<std::unique_ptr<MediaCaptureInput>>;
    auto device = RkHdmiCaptureSession::open(deviceId);
    if (!device) return Opened::failure(device.error());
    const auto& signal = device.value()->video();
    const auto& t = signal.timings;
    if (t.interlaced)
        return Opened::failure(ErrorInfo::unsupported("capture requires progressive timing"));
    auto format = v4l2PackedPixelFormat(signal.layout);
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
    const auto videoDuration = av_rescale_q(1, av_inv_q(rate), v4l2CaptureTimeBase);
    if (videoDuration <= 0)
        return Opened::failure(ErrorInfo::unsupported("HDMI frame period exceeds capture timestamp precision"));
    auto audio = device.value()->takeAudio();
    std::optional<MediaCaptureAudioFacts> pcm;
    if (audio) pcm = audio->pcm->facts();
    // HDMI RX rotates curr_buf and next_buf before completing the current frame.
    constexpr std::uint32_t receiverDmaSlots = 2;
    MediaCaptureInputFacts facts{static_cast<int>(t.width), static_cast<int>(t.height),
                                 format.value(), rate, v4l2CaptureTimeBase, receiverDmaSlots,
                                 signal.layout.plane_fmt[0].sizeimage, pcm};
    return Opened::success(std::make_unique<RkCaptureInput>(std::move(device.value()), facts, std::move(audio), videoDuration));
}

} // namespace media::ffmpeg::graph
#endif
