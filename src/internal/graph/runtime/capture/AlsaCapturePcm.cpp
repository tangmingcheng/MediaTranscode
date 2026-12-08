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
    explicit OpenPcm(snd_pcm_t* pcm) : m_pcm(pcm, snd_pcm_close) {}
private:
    std::unique_ptr<snd_pcm_t, decltype(&snd_pcm_close)> m_pcm;
};
}
#endif

Result<std::unique_ptr<AlsaCapturePcm>> AlsaCapturePcm::open(const std::string& device)
{
    using Opened = Result<std::unique_ptr<AlsaCapturePcm>>;
#ifdef MT_HAVE_ALSA_CAPTURE
    snd_pcm_t* pcm = nullptr;
    const int result = snd_pcm_open(&pcm, device.c_str(), SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK);
    if (result < 0)
        return Opened::failure(ErrorInfo::ioFailure("open HDMI capture PCM " + device + ": " + snd_strerror(result), -result));
    return Opened::success(std::make_unique<OpenPcm>(pcm));
#else
    return Opened::failure(ErrorInfo::unsupported("ALSA capture support is unavailable for " + device));
#endif
}
} // namespace media::ffmpeg::graph
#endif
