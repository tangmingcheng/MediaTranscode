#include "internal/graph/runtime/capture/AlsaCapturePcm.h"

#ifdef __linux__
#ifdef MT_HAVE_ALSA_CAPTURE
#include <alsa/asoundlib.h>
#endif

namespace media::ffmpeg::graph {
#ifdef MT_HAVE_ALSA_CAPTURE
namespace {
class OpenPcm final : public AlsaCapturePcm {
public:
    using Handle = std::unique_ptr<snd_pcm_t, decltype(&snd_pcm_close)>;
    OpenPcm(Handle pcm, unsigned channels) : m_pcm(std::move(pcm)), m_channels(channels) {}
    unsigned channels() const noexcept override { return m_channels; }
private:
    Handle m_pcm;
    unsigned m_channels;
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
    unsigned channels{};
    rc = snd_pcm_hw_params_get_channels(params, &channels);
    if (rc < 0) return failure("read negotiated channel count", rc);
    return Opened::success(std::make_unique<OpenPcm>(std::move(handle), channels));
#else
    return Opened::failure(ErrorInfo::unsupported("ALSA capture support is unavailable for " + device));
#endif
}
} // namespace media::ffmpeg::graph
#endif
