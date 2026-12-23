#include "DrmPlaneCommit.h"

#include <xf86drmMode.h>
#include <cerrno>
#include <memory>
#include <string_view>

namespace media::display {
Status DrmPlaneCommit::check(const DrmPrimeFramebuffer& frame) const
{
    if (!frame.id()) return Status::failure(ErrorInfo::invalidArgument("missing KMS check framebuffer"));
    return submit(frame.id(), DRM_MODE_ATOMIC_TEST_ONLY);
}

Status DrmPlaneCommit::present(const DrmPrimeFramebuffer& frame) const
{
    if (!frame.id()) return Status::failure(ErrorInfo::invalidArgument("missing KMS presentation framebuffer"));
    return submit(frame.id(), 0);
}

Status DrmPlaneCommit::detach() const
{
    return submit(0, 0);
}

Status DrmPlaneCommit::submit(unsigned fb, unsigned flags) const
{
    const auto& p = m_placement;
    if (m_fd < 0 || !p.plane || !p.crtc || !p.sourceWidth || !p.sourceHeight ||
        p.sourceWidth > UINT16_MAX || p.sourceHeight > UINT16_MAX || !p.width || !p.height)
        return Status::failure(ErrorInfo::invalidArgument("invalid KMS plane placement"));
    std::unique_ptr<drmModeObjectProperties, decltype(&drmModeFreeObjectProperties)> properties(
        drmModeObjectGetProperties(m_fd, p.plane, DRM_MODE_OBJECT_PLANE), drmModeFreeObjectProperties);
    if (!properties) return Status::failure(ErrorInfo::ioFailure("drmModeObjectGetProperties", errno));
    std::unique_ptr<drmModeAtomicReq, decltype(&drmModeAtomicFree)> request(
        drmModeAtomicAlloc(), drmModeAtomicFree);
    if (!request) return Status::failure(ErrorInfo::allocationFailed("drmModeAtomicAlloc"));

    struct Field { std::string_view name; uint64_t value; bool dimensions; };
    const Field fields[] = {
        {"FB_ID", fb, false}, {"CRTC_ID", fb ? p.crtc : 0, false},
        {"SRC_X", 0, true}, {"SRC_Y", 0, true},
        {"SRC_W", uint64_t(p.sourceWidth) << 16, true},
        {"SRC_H", uint64_t(p.sourceHeight) << 16, true},
        {"CRTC_X", p.x, true}, {"CRTC_Y", p.y, true},
        {"CRTC_W", p.width, true}, {"CRTC_H", p.height, true}
    };
    unsigned matched = 0;
    for (unsigned i = 0; i < properties->count_props; ++i) {
        std::unique_ptr<drmModePropertyRes, decltype(&drmModeFreeProperty)> prop(
            drmModeGetProperty(m_fd, properties->props[i]), drmModeFreeProperty);
        if (!prop) return Status::failure(ErrorInfo::ioFailure("drmModeGetProperty", errno));
        for (const auto& field : fields) {
            if ((!fb && field.dimensions) || field.name != prop->name) continue;
            const int rc = drmModeAtomicAddProperty(request.get(), p.plane, prop->prop_id, field.value);
            if (rc < 0) return Status::failure(ErrorInfo::ioFailure("drmModeAtomicAddProperty", -rc));
            ++matched;
        }
    }
    if (matched != (fb ? std::size(fields) : 2u))
        return Status::failure(ErrorInfo::unsupported("incomplete KMS plane properties"));
    if (drmModeAtomicCommit(m_fd, request.get(), flags, nullptr) != 0)
        return Status::failure(ErrorInfo::ioFailure("drmModeAtomicCommit", errno));
    return Status::success();
}
} // namespace media::display
