#include "internal/graph/runtime/capture/AlsaCapturePcm.h"

#ifdef __linux__
#ifdef MT_HAVE_ALSA_CAPTURE
#include <alsa/asoundlib.h>
#include <algorithm>
#include <limits>
#include <optional>
#endif

namespace media::ffmpeg::graph {
#ifdef MT_HAVE_ALSA_CAPTURE
namespace {
class OpenPcm final : public AlsaCapturePcm {
public:
    using Handle = std::unique_ptr<snd_pcm_t, decltype(&snd_pcm_close)>;
    OpenPcm(Handle pcm, MediaCaptureAudioFacts facts)
        : m_pcm(std::move(pcm)), m_facts(facts) {}
    Result<void> start() override
    {
        const int rc = snd_pcm_start(m_pcm.get());
        if (rc < 0) return Result<void>::failure(ErrorInfo::ioFailure("start capture PCM: " + std::string(snd_strerror(rc)), -rc));
        return Result<void>::success();
    }

    Result<FramePtr> read(int maxSamples) override
    {
        using Block = Result<FramePtr>;
        if (maxSamples <= 0) return Block::failure(ErrorInfo::invalidArgument("PCM block needs a positive sample limit"));
        snd_pcm_uframes_t available{};
        snd_htimestamp_t stamp{};
        const int rc = snd_pcm_htimestamp(m_pcm.get(), &available, &stamp);
        if (rc == -EAGAIN) return Block::failure(ErrorInfo::wouldBlock("PCM timestamp not ready"));
        if (rc < 0) return Block::failure(ErrorInfo::ioFailure("query capture timestamp: " + std::string(snd_strerror(rc)), -rc));
        const int blockSamples = std::min(maxSamples, m_facts.periodSamples);
        if (m_partial && m_partial->nb_samples != blockSamples)
            return Block::failure(ErrorInfo::invalidArgument("PCM block geometry changed during a partial read"));
        const int remaining = blockSamples - m_filled;
        if (available < static_cast<snd_pcm_uframes_t>(remaining))
            return Block::failure(ErrorInfo::wouldBlock("PCM block not ready"));
        if (stamp.tv_sec < 0 || stamp.tv_nsec < 0 || stamp.tv_nsec >= 1000000000 ||
            stamp.tv_sec > (INT64_MAX - stamp.tv_nsec) / 1000000000 || available > INT64_MAX)
            return Block::failure(ErrorInfo::ioFailure("invalid PCM hardware position or timestamp"));
        if (!m_partial) {
            FramePtr frame(av_frame_alloc());
            if (!frame) return Block::failure(ErrorInfo::allocationFailed("allocate PCM capture frame"));
            frame->format = m_facts.format;
            frame->sample_rate = m_facts.sampleRate;
            frame->nb_samples = blockSamples;
            frame->time_base = m_facts.timestampTimeBase();
            av_channel_layout_default(&frame->ch_layout, m_facts.channels);
            const int allocated = av_frame_get_buffer(frame.get(), 0);
            if (allocated < 0) return Block::failure(ErrorInfo::ffmpegFailure("allocate PCM capture samples", allocated));
            m_partial = std::move(frame);
        }
        const auto offset = snd_pcm_frames_to_bytes(m_pcm.get(), m_filled);
        const auto samples = snd_pcm_readi(m_pcm.get(), m_partial->data[0] + offset, remaining);
        if (samples == -EAGAIN || samples == 0) return Block::failure(ErrorInfo::wouldBlock("PCM samples not ready"));
        if (samples < 0) return Block::failure(ErrorInfo::ioFailure("read capture PCM: " + std::string(snd_strerror(samples)), -samples));
        if (!m_nextPts) {
            const auto hardwarePts = av_rescale(stamp.tv_sec * INT64_C(1000000000) + stamp.tv_nsec,
                                                m_facts.sampleRate, 1000000000);
            m_nextPts = hardwarePts - static_cast<int64_t>(available);
        }
        m_filled += static_cast<int>(samples);
        if (m_filled < blockSamples) return Block::failure(ErrorInfo::wouldBlock("PCM block partially read"));
        if (*m_nextPts > INT64_MAX - blockSamples)
            return Block::failure(ErrorInfo::ioFailure("PCM capture timeline overflow"));
        m_partial->pts = *m_nextPts;
        m_partial->duration = blockSamples;
        *m_nextPts += blockSamples;
        m_filled = 0;
        return Block::success(std::move(m_partial));
    }

    const MediaCaptureAudioFacts& facts() const noexcept override { return m_facts; }
private:
    Handle m_pcm;
    MediaCaptureAudioFacts m_facts;
    std::optional<int64_t> m_nextPts;
    FramePtr m_partial;
    int m_filled = 0;
};
}
#endif

Result<std::unique_ptr<AlsaCapturePcm>> AlsaCapturePcm::open(const std::string& device, int sourceRate)
{
    using Opened = Result<std::unique_ptr<AlsaCapturePcm>>;
#ifdef MT_HAVE_ALSA_CAPTURE
    snd_pcm_t* pcm = nullptr;
    const int result = snd_pcm_open(&pcm, device.c_str(), SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK);
    if (result < 0)
        return Opened::failure(ErrorInfo::ioFailure("open HDMI capture PCM " + device + ": " + snd_strerror(result), -result));
    OpenPcm::Handle handle(pcm, snd_pcm_close);
    snd_pcm_hw_params_t* params;
    snd_pcm_hw_params_alloca(&params);
    const auto failure = [&](const char* operation, int error) {
        return Opened::failure(ErrorInfo::ioFailure(device + " " + operation + ": " + snd_strerror(error), -error));
    };
    int rc = snd_pcm_hw_params_any(pcm, params);
    if (rc < 0) return failure("query PCM hardware parameters", rc);
    rc = snd_pcm_hw_params_set_access(pcm, params, SND_PCM_ACCESS_RW_INTERLEAVED);
    if (rc < 0) return failure("select interleaved PCM capture", rc);
    rc = snd_pcm_hw_params_set_format(pcm, params, SND_PCM_FORMAT_S16);
    if (rc < 0) return failure("select signed 16-bit PCM capture", rc);
    rc = snd_pcm_hw_params_set_rate(pcm, params, sourceRate, 0);
    if (rc < 0) return failure("select receiver sample rate", rc);
    rc = snd_pcm_hw_params(pcm, params);
    if (rc < 0) return failure("apply PCM capture parameters", rc);
    snd_pcm_sw_params_t* software;
    snd_pcm_sw_params_alloca(&software);
    rc = snd_pcm_sw_params_current(pcm, software);
    if (rc < 0) return failure("query PCM software parameters", rc);
    rc = snd_pcm_sw_params_set_tstamp_mode(pcm, software, SND_PCM_TSTAMP_ENABLE);
    if (rc < 0) return failure("enable capture timestamps", rc);
    rc = snd_pcm_sw_params_set_tstamp_type(pcm, software, SND_PCM_TSTAMP_TYPE_MONOTONIC);
    if (rc < 0) return failure("select monotonic capture clock", rc);
    rc = snd_pcm_sw_params(pcm, software);
    if (rc < 0) return failure("apply monotonic capture clock", rc);
    rc = snd_pcm_sw_params_current(pcm, software);
    if (rc < 0) return failure("read applied PCM timestamp configuration", rc);
    snd_pcm_tstamp_t mode;
    rc = snd_pcm_sw_params_get_tstamp_mode(software, &mode);
    if (rc < 0) return failure("read PCM timestamp mode", rc);
    snd_pcm_tstamp_type_t clock;
    rc = snd_pcm_sw_params_get_tstamp_type(software, &clock);
    if (rc < 0) return failure("read PCM timestamp clock", rc);
    if (mode != SND_PCM_TSTAMP_ENABLE || clock != SND_PCM_TSTAMP_TYPE_MONOTONIC)
        return Opened::failure(ErrorInfo::unsupported(device + " did not enable monotonic PCM capture timestamps"));
    unsigned channels{};
    rc = snd_pcm_hw_params_get_channels(params, &channels);
    if (rc < 0) return failure("read negotiated channel count", rc);
    snd_pcm_uframes_t period{};
    rc = snd_pcm_hw_params_get_period_size(params, &period, nullptr);
    if (rc < 0) return failure("read negotiated PCM period size", rc);
    if (!period || period > std::numeric_limits<int>::max())
        return Opened::failure(ErrorInfo::unsupported("PCM period exceeds supported frame size"));
    snd_pcm_uframes_t buffer{};
    rc = snd_pcm_hw_params_get_buffer_size(params, &buffer);
    if (rc < 0) return failure("read negotiated PCM buffer size", rc);
    if (buffer < period || !channels || channels > std::numeric_limits<int>::max())
        return Opened::failure(ErrorInfo::unsupported("invalid negotiated PCM capture geometry"));
    MediaCaptureAudioFacts facts{sourceRate, static_cast<int>(channels), AV_SAMPLE_FMT_S16,
                                static_cast<int>(period), buffer};
    return Opened::success(std::make_unique<OpenPcm>(std::move(handle), facts));
#else
    return Opened::failure(ErrorInfo::unsupported("ALSA capture support is unavailable for " + device));
#endif
}
} // namespace media::ffmpeg::graph
#endif
