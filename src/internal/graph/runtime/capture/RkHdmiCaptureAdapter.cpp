#include "internal/graph/runtime/capture/RkHdmiCaptureAdapter.h"

#ifdef __linux__
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/runtime/capture/RkHdmiAudioProbe.h"
#include "internal/graph/runtime/capture/RkHdmiCaptureSession.h"
#include "internal/graph/runtime/capture/V4l2VideoFrameAdapter.h"
#include "internal/graph/runtime/capture/RgaCaptureFrames.h"
#include <chrono>
#include <limits>

namespace media::ffmpeg::graph {
namespace {

class RkCaptureInput final : public MediaCaptureInput {
public:
    RkCaptureInput(std::unique_ptr<RkHdmiCaptureSession> device, MediaCaptureInputFacts facts,
                   std::optional<RkHdmiAudioSource> audio, std::int64_t videoDuration, std::int64_t activeScanUs)
        : m_device(std::move(device)), m_facts(facts), m_audio(std::move(audio)), m_videoDuration(videoDuration), m_activeScanUs(activeScanUs) {}

    ~RkCaptureInput() override
    {
        if (m_pool) m_pool->stopStreaming();
    }

    const MediaCaptureInputFacts& facts() const noexcept override { return m_facts; }

#ifdef MT_HAVE_RGA_CANVAS
    bool offersIndependentHardwareFrames() const noexcept override
    {
        return m_facts.pixelFormat == AV_PIX_FMT_BGR24;
    }

    Result<void> prepareIndependentHardwareFrames() override
    {
        return m_transfer.emplace().prepare(m_facts);
    }
#endif

    Result<void> startVideo(std::uint32_t count) override
    {
        if (!m_device) return Result<void>::failure(ErrorInfo::invalidArgument("capture session already consumed"));
        const auto* receiver = m_device.get();
        auto buffers = V4l2CaptureBuffers::prepare(std::move(m_device), count);
        if (!buffers) return Result<void>::failure(buffers.error());
        if (m_facts.hardwareSurfaceFormat) {
            auto exported = buffers.value()->exportDmaBuffers();
            if (!exported) return exported;
        }
        auto started = V4l2CaptureBuffers::start(std::move(buffers.value()));
        if (!started) return Result<void>::failure(started.error());
        m_pool = std::move(started.value());
        m_receiver = receiver; // Borrowed from the streaming pool, which owns the session.
        m_videoWaitStart = Clock::now();
        m_nextSignalCheck = m_videoWaitStart + std::chrono::microseconds(m_videoDuration);
        return Result<void>::success();
    }

    Result<MediaCapturedVideo> readVideo() override
    {
        if (!m_pool) return Result<MediaCapturedVideo>::failure(ErrorInfo::notInitialized("capture has not started"));
        auto frame = m_pool->dequeue();
        const auto now = Clock::now();
        const auto period = std::chrono::microseconds(m_videoDuration);
        if (!frame && frame.error().code != ErrorCode::WouldBlock)
            return Result<MediaCapturedVideo>::failure(frame.error());
        // A silent receiver may not raise POLLPRI. Confirm an inconclusive
        // watchdog sample at the next frame or period, whichever comes first.
        // A dequeued frame stays under its original lease until validation.
        if (frame ? m_confirmTiming : now >= m_nextSignalCheck) {
            const auto gap = std::chrono::duration_cast<std::chrono::microseconds>(now - m_videoWaitStart);
            auto status = m_receiver->verifySignal(RkHdmiVideoWait{
                m_previousSequence, gap.count(), m_videoDuration, ++m_videoWaitChecks, m_confirmTiming});
            m_nextSignalCheck = Clock::now() + period;
            if (!status) {
                if (status.error().code == ErrorCode::WouldBlock) m_confirmTiming = true;
                return Result<MediaCapturedVideo>::failure(status.error());
            }
            if (m_confirmTiming) {
                auto events = m_receiver->checkSourceEvents();
                if (!events) return Result<MediaCapturedVideo>::failure(events.error());
                m_confirmTiming = false;
                ++m_timingConfirmations;
                mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::RuntimeNode,
                    "hdmi_timing_confirmed video_wait_checks=" + std::to_string(m_videoWaitChecks) +
                    " frame_ready=" + std::to_string(static_cast<bool>(frame)) +
                    " elapsed_us=" + std::to_string(gap.count()));
            }
        }
        if (!frame) return Result<MediaCapturedVideo>::failure(frame.error());
        m_videoWaitStart = now;
        m_nextSignalCheck = now + period;
        // Audio can change without a video source event. Sample once per
        // delivered frame, never on repeated nonblocking dequeue attempts.
        auto rate = probeRkHdmiAudioRate(m_receiver->descriptor());
        if (!rate) return Result<MediaCapturedVideo>::failure(rate.error());
        if (rate.value().has_value() != m_facts.audio.has_value()) {
            // The last queued frame can outlive the link and its audio packets.
            if (!rate.value()) {
                auto signal = m_receiver->verifySignal(RkHdmiAudioLoss{frame.value()->sequence()});
                if (!signal) return Result<MediaCapturedVideo>::failure(signal.error());
            }
            return Result<MediaCapturedVideo>::failure(ErrorInfo::hardwareUnavailable(
                rate.value() ? "HDMI audio appeared; reopen capture"
                             : "HDMI audio disappeared; reopen capture"));
        }
        if (rate.value() && *rate.value() != m_facts.audio->sampleRate)
            return Result<MediaCapturedVideo>::failure(ErrorInfo::hardwareUnavailable(
                "HDMI audio sample rate changed; reopen capture"));
        const auto receivedAt = frame.value()->receivedAtNs();
        const auto sequence = frame.value()->sequence();
        if ((frame.value()->flags() & V4L2_BUF_FLAG_TSTAMP_SRC_MASK) != V4L2_BUF_FLAG_TSTAMP_SRC_EOF)
            return Result<MediaCapturedVideo>::failure(ErrorInfo::unsupported("HDMI receiver requires an end-of-frame timestamp"));
#ifdef MT_HAVE_RGA_CANVAS
        const int dma = m_transfer ? frame.value()->dmaBufDescriptor(0) : -1;
#endif
        auto wrapped = wrapV4l2PackedVideoFrame(std::move(frame.value()));
        if (!wrapped) return Result<MediaCapturedVideo>::failure(wrapped.error());
        // Keep the raw driver stamp for capture diagnostics. Media PTS denotes
        // the first active pixel, in the same monotonic domain as PCM sample 0.
        m_lastPts = wrapped.value()->pts;
        wrapped.value()->pts -= m_activeScanUs;
        if (!m_previousSequence) m_firstPts = m_lastPts;
        if (m_previousSequence && sequence != static_cast<std::uint32_t>(*m_previousSequence + 1U))
            ++m_sequenceBreaks;
        m_previousSequence = sequence;
        ++m_dequeued;
        wrapped.value()->duration = m_videoDuration;
#ifdef MT_HAVE_RGA_CANVAS
        if (m_transfer) {
            auto converted = m_transfer->convert(*wrapped.value(), dma);
            if (!converted) return Result<MediaCapturedVideo>::failure(converted.error());
            wrapped = std::move(converted);
        }
#endif
        return Result<MediaCapturedVideo>::success({std::move(wrapped).value(), receivedAt});
    }

    Result<void> stop() override
    {
        m_audio.reset();
        const auto stopped = m_pool ? m_pool->stopStreaming() : V4l2CaptureBuffers::StopResult{};
        if (m_previousSequence)
            mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::Summary, MediaGraphDiagnosticPhase::RuntimeNode,
                "HDMI capture dequeued=" + std::to_string(m_dequeued) +
                " pool_slots=" + std::to_string(m_pool->count()) +
                " peak_leased_slots=" + std::to_string(m_pool->peakLeasedSlots()) +
                " v4l2_sequence_discontinuities=" + std::to_string(m_sequenceBreaks) +
                " video_wait_checks=" + std::to_string(m_videoWaitChecks) +
                " timing_confirmations=" + std::to_string(m_timingConfirmations) +
                " last_sequence=" + std::to_string(*m_previousSequence) +
                " first_pts_us=" + std::to_string(m_firstPts) + " last_pts_us=" + std::to_string(m_lastPts));
        if (stopped.returnError) {
            std::string detail = "returning V4L2 frame to driver (VIDIOC_QBUF)";
            if (stopped.streamOffError)
                detail += "; HDMI VIDIOC_STREAMOFF also failed (native=" +
                    std::to_string(stopped.streamOffError) + ")";
            return Result<void>::failure(ErrorInfo::ioFailure(detail, stopped.returnError));
        }
        if (stopped.streamOffError)
            return Result<void>::failure(ErrorInfo::ioFailure("HDMI VIDIOC_STREAMOFF", stopped.streamOffError));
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
#ifdef MT_HAVE_RGA_CANVAS
    std::optional<RgaCaptureFrames> m_transfer;
#endif
    std::optional<RkHdmiAudioSource> m_audio;
    std::int64_t m_videoDuration;
    std::int64_t m_activeScanUs;
    std::optional<std::uint32_t> m_previousSequence;
    std::int64_t m_firstPts{};
    std::int64_t m_lastPts{};
    std::uint64_t m_dequeued{};
    std::uint64_t m_sequenceBreaks{};
    using Clock = std::chrono::steady_clock;
    Clock::time_point m_videoWaitStart{};
    Clock::time_point m_nextSignalCheck{};
    std::uint64_t m_videoWaitChecks{};
    bool m_confirmTiming{};
    std::uint64_t m_timingConfirmations{};
    std::shared_ptr<V4l2CaptureBuffers> m_pool;
    const RkHdmiCaptureSession* m_receiver{};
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
    if (!t.width || !t.height || !t.pixelclock || t.width > limit || t.height > limit ||
        t.pixelclock > INT64_MAX || columns > INT64_MAX / rows)
        return Opened::failure(ErrorInfo::unsupported("capture timing exceeds representable range"));
    AVRational rate{};
    av_reduce(&rate.num, &rate.den, t.pixelclock, columns * rows, limit);
    if (rate.num <= 0 || rate.den <= 0)
        return Opened::failure(ErrorInfo::unsupported("invalid HDMI capture cadence"));
    const auto videoDuration = av_rescale_q(1, av_inv_q(rate), v4l2CaptureTimeBase);
    if (videoDuration <= 0)
        return Opened::failure(ErrorInfo::unsupported("HDMI frame period exceeds capture timestamp precision"));
    // Horizontal blanking elapses between active lines. Vertical blanking
    // follows the last active pixel and is not part of the active scan.
    const auto activePixelIntervals = (t.height - 1) * columns + t.width - 1;
    const auto activeScanUs = av_rescale(activePixelIntervals, AV_TIME_BASE, t.pixelclock);
    if (activeScanUs < 0 || activeScanUs > videoDuration)
        return Opened::failure(ErrorInfo::unsupported("HDMI active scan exceeds representable frame duration"));
    auto audio = device.value()->takeAudio();
    std::optional<MediaCaptureAudioFacts> pcm;
    if (audio) pcm = audio->pcm->facts();
    // HDMI RX rotates curr_buf and next_buf before completing the current frame.
    constexpr std::uint32_t receiverDmaSlots = 2;
    MediaCaptureInputFacts facts{static_cast<int>(t.width), static_cast<int>(t.height),
                                 format.value(), rate, v4l2CaptureTimeBase, receiverDmaSlots,
                                 signal.layout.plane_fmt[0].sizeimage, pcm};
    return Opened::success(std::make_unique<RkCaptureInput>(std::move(device.value()), facts, std::move(audio), videoDuration, activeScanUs));
}

} // namespace media::ffmpeg::graph
#endif
