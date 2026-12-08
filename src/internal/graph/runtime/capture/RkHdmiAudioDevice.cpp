#include "internal/graph/runtime/capture/RkHdmiAudioDevice.h"

#ifdef __linux__
#include <charconv>
#include <filesystem>
#include <string_view>

namespace media::ffmpeg::graph {

Result<std::string> resolveRkHdmiCapturePcm()
{
    namespace fs = std::filesystem;
    using Device = Result<std::string>;
    std::error_code error;
    const auto control = fs::canonical("/dev/snd/by-path/platform-hdmiin-sound", error);
    if (error) return Device::failure(ErrorInfo::ioFailure("resolve HDMI input sound card: " + error.message(), error.value()));
    const std::string controlName = control.filename().string();
    constexpr std::string_view prefix = "controlC";
    if (!controlName.starts_with(prefix))
        return Device::failure(ErrorInfo::ioFailure("HDMI sound-card alias does not resolve to an ALSA control"));
    const auto digits = std::string_view(controlName).substr(prefix.size());
    unsigned card{};
    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), card);
    if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size())
        return Device::failure(ErrorInfo::ioFailure("invalid ALSA card index for HDMI input"));

    const auto pcmPrefix = "pcmC" + std::to_string(card) + "D";
    std::string capture;
    fs::directory_iterator entry(control.parent_path(), error), end;
    while (!error && entry != end) {
        const auto name = entry->path().filename().string();
        if (name.starts_with(pcmPrefix) && name.ends_with('c')) {
            if (!capture.empty())
                return Device::failure(ErrorInfo::unsupported("HDMI sound card exposes multiple capture devices"));
            const auto number = std::string_view(name).substr(pcmPrefix.size(), name.size() - pcmPrefix.size() - 1);
            unsigned device{};
            const auto index = std::from_chars(number.data(), number.data() + number.size(), device);
            if (index.ec != std::errc{} || index.ptr != number.data() + number.size())
                return Device::failure(ErrorInfo::ioFailure("invalid HDMI PCM capture device index"));
            capture = "hw:" + std::to_string(card) + "," + std::to_string(device);
        }
        entry.increment(error);
    }
    if (error) return Device::failure(ErrorInfo::ioFailure("enumerate HDMI capture devices: " + error.message(), error.value()));
    if (capture.empty()) return Device::failure(ErrorInfo::hardwareUnavailable("HDMI sound card has no capture PCM"));
    return Device::success(std::move(capture));
}

} // namespace media::ffmpeg::graph
#endif
