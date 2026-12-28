#include "DrmPlaneCommit.h"

#include <cerrno>
#include <memory>

namespace media::display {
namespace {
using Wait = ffmpeg::graph::MediaPresentationWait;

struct ModeBlob {
    explicit ModeBlob(int fd) : fd(fd) {}
    ModeBlob(const ModeBlob&) = delete;
    ModeBlob& operator=(const ModeBlob&) = delete;
    ~ModeBlob() { if (id) drmModeDestroyPropertyBlob(fd, id); }

    int fd;
    unsigned id{};
};
} // namespace

DrmCommitStatus DrmPlaneCommit::present(const DrmPrimeFramebuffer& frame, bool first) const
{
    if (!frame.id())
        return DrmCommitStatus::failure({ErrorInfo::invalidArgument("missing KMS presentation framebuffer"), Wait::None});
    return submit(frame.id(), first);
}

Status DrmPlaneCommit::detach(const DrmPrimeFramebuffer& frame) const
{
    std::unique_ptr<drmModePlane, decltype(&drmModeFreePlane)> current(
        drmModeGetPlane(m_fd, m_placement.plane), drmModeFreePlane);
    if (!current) return Status::failure(ErrorInfo::ioFailure("drmModeGetPlane on detach", errno));
    // Do not disable a plane that was already detached or replaced by a modeset.
    if (current->fb_id != frame.id() || current->crtc_id != m_placement.crtc) return Status::success();
    auto result = submit(0, true);
    return result ? Status::success() : Status::failure(result.error().error);
}

DrmCommitStatus DrmPlaneCommit::submit(unsigned fb, bool changeRoute) const
{
    const auto& p = m_placement;
    std::unique_ptr<drmModeAtomicReq, decltype(&drmModeAtomicFree)> request(
        drmModeAtomicAlloc(), drmModeAtomicFree);
    if (!request)
        return DrmCommitStatus::failure({ErrorInfo::allocationFailed("drmModeAtomicAlloc"), Wait::None});

    int error = 0;
    const auto add = [&](unsigned object, unsigned property, std::uint64_t value) {
        if (error) return;
        const int rc = drmModeAtomicAddProperty(request.get(), object, property, value);
        if (rc < 0) error = -rc;
    };
    ModeBlob blob(m_fd);
    unsigned flags = 0;
    if (changeRoute && p.activation) {
        const auto& a = *p.activation;
        if (fb && drmModeCreatePropertyBlob(m_fd, &a.mode, sizeof(a.mode), &blob.id) != 0)
            return DrmCommitStatus::failure({ErrorInfo::ioFailure("drmModeCreatePropertyBlob", errno), Wait::None});
        add(a.connector, a.connectorCrtc, fb ? p.crtc : 0);
        add(p.crtc, a.crtcMode, blob.id);
        add(p.crtc, a.crtcActive, fb ? 1 : 0);
        flags |= DRM_MODE_ATOMIC_ALLOW_MODESET;
    }
    add(p.plane, p.framebuffer, fb);
    add(p.plane, p.planeCrtc, fb ? p.crtc : 0);
    if (fb) {
        for (const auto& field : p.geometry) add(p.plane, field.property, field.value);
    }
    if (error)
        return DrmCommitStatus::failure({ErrorInfo::ioFailure("drmModeAtomicAddProperty", error), Wait::None});

    // Test and apply the same real framebuffer, mode blob and property set.
    if (changeRoute &&
        drmModeAtomicCommit(m_fd, request.get(), flags | DRM_MODE_ATOMIC_TEST_ONLY, nullptr) != 0) {
        const int code = errno;
        const bool rejected = code == EINVAL || code == ERANGE || code == ENOSPC || code == EBUSY;
        return DrmCommitStatus::failure({ErrorInfo::ioFailure("drmModeAtomicCommit TEST_ONLY", code),
            rejected ? Wait::Plane : Wait::None});
    }
    if (drmModeAtomicCommit(m_fd, request.get(), flags, nullptr) != 0) {
        const int code = errno;
        return DrmCommitStatus::failure({ErrorInfo::ioFailure("drmModeAtomicCommit", code),
            code == EBUSY || code == ENOSPC ? Wait::Plane : Wait::None});
    }
    return DrmCommitStatus::success();
}
} // namespace media::display
