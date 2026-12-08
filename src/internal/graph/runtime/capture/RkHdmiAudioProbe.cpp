#include "internal/graph/runtime/capture/RkHdmiAudioProbe.h"

#ifdef __linux__
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <sys/sysmacros.h>

namespace media::ffmpeg::graph {
namespace {

Result<int> readReceiverAttribute(const std::string& path)
{
    const auto closeFile = [](std::FILE* file) { std::fclose(file); };
    std::unique_ptr<std::FILE, decltype(closeFile)> file(std::fopen(path.c_str(), "r"), closeFile);
    if (!file) {
        const int error = errno;
        return Result<int>::failure(ErrorInfo::ioFailure("cannot open " + path, error));
    }
    char buffer[32];
    const auto size = std::fread(buffer, 1, sizeof(buffer), file.get());
    if (std::ferror(file.get())) {
        const int error = errno;
        return Result<int>::failure(ErrorInfo::ioFailure("cannot read " + path, error));
    }
    const char* end = buffer + size;
    if (end != buffer && end[-1] == '\n') --end;
    int value{};
    const auto parsed = std::from_chars(buffer, end, value);
    if (size == sizeof(buffer) || parsed.ec != std::errc{} || parsed.ptr != end) {
        return Result<int>::failure(ErrorInfo::ioFailure("invalid integer in " + path));
    }
    return Result<int>::success(value);
}

} // namespace

Result<std::optional<int>> probeRkHdmiAudioRate(int videoDescriptor)
{
    using Probe = Result<std::optional<int>>;
    struct stat device{};
    if (::fstat(videoDescriptor, &device) < 0) {
        const int error = errno;
        return Probe::failure(ErrorInfo::ioFailure("fstat on HDMI capture descriptor failed", error));
    }
    if (!S_ISCHR(device.st_mode)) {
        return Probe::failure(ErrorInfo::invalidArgument("HDMI capture requires a character device"));
    }
    const auto receiver = "/sys/dev/char/" + std::to_string(major(device.st_rdev)) + ":" +
                          std::to_string(minor(device.st_rdev)) + "/device/hdmirx/hdmirx/";
    auto present = readReceiverAttribute(receiver + "audio_present");
    if (!present) return Probe::failure(present.error());
    if (present.value() == 0) return Probe::success(std::nullopt);
    if (present.value() != 1) return Probe::failure(ErrorInfo::ioFailure("invalid HDMI audio presence flag"));

    auto rate = readReceiverAttribute(receiver + "audio_rate");
    if (!rate) return Probe::failure(rate.error());
    if (rate.value() <= 0) return Probe::failure(ErrorInfo::ioFailure("invalid HDMI source sample rate"));
    return Probe::success(rate.value());
}

} // namespace media::ffmpeg::graph
#endif
