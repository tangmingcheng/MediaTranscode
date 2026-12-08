#include "internal/graph/runtime/capture/MediaCaptureInput.h"
#include "internal/graph/runtime/capture/RkHdmiCaptureAdapter.h"

namespace media::ffmpeg::graph {

Result<std::unique_ptr<MediaCaptureInput>> MediaCaptureInput::open(const std::string& deviceId)
{
#ifdef __linux__
    return openRkHdmiCapture(deviceId);
#else
    (void)deviceId;
    return Result<std::unique_ptr<MediaCaptureInput>>::failure(
        ErrorInfo::unsupported("no HDMI capture adapter is available on this platform"));
#endif
}

} // namespace media::ffmpeg::graph
