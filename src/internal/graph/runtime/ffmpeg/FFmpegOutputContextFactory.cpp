#include "internal/graph/runtime/ffmpeg/FFmpegOutputContextFactory.h"
#include "internal/graph/runtime/ffmpeg/FFmpegGraphError.h"

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/opt.h>
}

#include <utility>

namespace media::ffmpeg::graph {

::media::Result<::media::ffmpeg::OutputFormatContextPtr> FFmpegOutputContextFactory::open(
    const std::string& url,
    const std::string& formatName, const std::string& transport)
{
    if (formatName.empty()) {
        return ::media::Result<::media::ffmpeg::OutputFormatContextPtr>::failure(
            ::media::ErrorInfo::invalidArgument(
                "FFmpeg format-context output requires format"));
    }
    AVFormatContext* raw = nullptr;
    const int allocRet = avformat_alloc_output_context2(
        &raw, nullptr, formatName.c_str(), url.c_str());
    if (allocRet < 0 || !raw) {
        return ::media::Result<::media::ffmpeg::OutputFormatContextPtr>::failure(
            FFmpegGraphError::fromCode(
                allocRet < 0 ? allocRet : AVERROR_UNKNOWN,
                "avformat_alloc_output_context2"));
    }
    ::media::ffmpeg::OutputFormatContextPtr context(raw);
    if (formatName == "rtsp") {
        if (transport.empty() || !raw->priv_data)
            return ::media::Result<::media::ffmpeg::OutputFormatContextPtr>::failure(
                ::media::ErrorInfo::invalidArgument("RTSP publication requires planned transport"));
        const int ret = av_opt_set(raw->priv_data, "rtsp_transport", transport.c_str(), 0);
        if (ret < 0)
            return ::media::Result<::media::ffmpeg::OutputFormatContextPtr>::failure(FFmpegGraphError::fromCode(ret, "rtsp_transport"));
    }
    if (context->oformat && !(context->oformat->flags & AVFMT_NOFILE)) {
        const int openRet = avio_open(&context->pb, url.c_str(), AVIO_FLAG_WRITE);
        if (openRet < 0) {
            return ::media::Result<::media::ffmpeg::OutputFormatContextPtr>::failure(
                FFmpegGraphError::fromCode(openRet, "avio_open"));
        }
    }
    return ::media::Result<::media::ffmpeg::OutputFormatContextPtr>::success(std::move(context));
}

} // namespace media::ffmpeg::graph
