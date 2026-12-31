#include "DrmPrimeFramebuffer.h"

extern "C" {
#include <libavutil/hwcontext_drm.h>
}
#include <drm_fourcc.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <cerrno>
#include <limits>

namespace media::display {
DrmPrimeFramebuffer::~DrmPrimeFramebuffer()
{
    if (m_id) drmModeRmFB(m_fd, m_id);
}

Status DrmPrimeFramebuffer::release()
{
    if (m_id && drmModeRmFB(m_fd, m_id) != 0)
        return Status::failure(ErrorInfo::ioFailure("drmModeRmFB", errno));
    m_id = 0;
    m_fd = -1;
    m_frame.reset();
    return Status::success();
}

Status DrmPrimeFramebuffer::importLinear(int kmsFd, std::mutex& imports, const AVFrame& source, unsigned plannedFourcc)
{
    if (kmsFd < 0 || m_id || source.format != AV_PIX_FMT_DRM_PRIME ||
        !source.data[0] || !source.buf[0] || source.width <= 0 || source.height <= 0)
        return Status::failure(ErrorInfo::invalidArgument("invalid KMS target or unowned DRM PRIME frame"));
    const auto& description = *reinterpret_cast<const AVDRMFrameDescriptor*>(source.data[0]);
    const auto& object = description.objects[0];
    const auto& layer = description.layers[0];
    if (description.nb_objects != 1 || description.nb_layers != 1 ||
        object.fd < 0 || object.format_modifier != DRM_FORMAT_MOD_LINEAR ||
        layer.format != plannedFourcc || layer.nb_planes <= 0 || layer.nb_planes > 4 ||
        layer.nb_planes > AV_DRM_MAX_PLANES)
        return Status::failure(ErrorInfo::unsupported("KMS requires the planned linear single-object layout"));

    uint32_t handles[4]{}, pitches[4]{}, offsets[4]{};
    for (int i = 0; i < layer.nb_planes; ++i) {
        const auto& plane = layer.planes[i];
        if (plane.object_index != 0 || plane.pitch <= 0 || plane.offset < 0 ||
            plane.pitch > std::numeric_limits<uint32_t>::max() ||
            plane.offset > std::numeric_limits<uint32_t>::max() ||
            static_cast<size_t>(plane.offset) >= object.size ||
            static_cast<size_t>(plane.pitch) > object.size - static_cast<size_t>(plane.offset))
            return Status::failure(ErrorInfo::invalidArgument("invalid DRM PRIME plane extent"));
        pitches[i] = static_cast<uint32_t>(plane.pitch);
        offsets[i] = static_cast<uint32_t>(plane.offset);
    }
    auto retained = ffmpeg::makeFrame();
    if (!retained) return Status::failure(ErrorInfo::allocationFailed("KMS frame reference"));
    const int rc = av_frame_ref(retained.get(), &source);
    if (rc < 0) return Status::failure(ErrorInfo::ffmpegFailure("KMS av_frame_ref", rc));

    // On a shared DRM file two imports of one DMA-BUF can alias the same GEM
    // handle. Finish AddFB2 and GEM_CLOSE before another worker imports it.
    std::lock_guard lock(imports);
    drm_gem_close gem{};
    if (drmPrimeFDToHandle(kmsFd, object.fd, &gem.handle) != 0)
        return Status::failure(ErrorInfo::ioFailure("drmPrimeFDToHandle", errno));
    for (int i = 0; i < layer.nb_planes; ++i) handles[i] = gem.handle;
    uint32_t fb = 0;
    const int add = drmModeAddFB2(kmsFd, source.width, source.height, layer.format,
        handles, pitches, offsets, &fb, 0);
    const int addError = errno;
    // The framebuffer now references the GEM object. Never retain a PRIME
    // handle across imports: a repeated import can return the same handle.
    const int closeResult = drmIoctl(kmsFd, DRM_IOCTL_GEM_CLOSE, &gem);
    const int closeError = errno;
    if (add != 0) return Status::failure(ErrorInfo::ioFailure("drmModeAddFB2", addError));
    m_fd = kmsFd;
    m_id = fb;
    m_frame = std::move(retained);
    if (closeResult != 0) return Status::failure(ErrorInfo::ioFailure("DRM_IOCTL_GEM_CLOSE", closeError));
    return Status::success();
}
} // namespace media::display
