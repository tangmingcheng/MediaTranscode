#include "DrmPlaneCommit.h"

#include <cerrno>
#include <memory>
#include <string>
#include <utility>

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

DrmCommitStatus DrmPlaneCommit::present(const DrmPrimeFramebuffer& frame, bool first,
    ffmpeg::graph::MediaPresentationReceipt& receipt) const
{
    if (!frame.id())
        return DrmCommitStatus::failure({ErrorInfo::invalidArgument("missing KMS presentation framebuffer"), Wait::None});
    return submit(frame.id(), first, &receipt);
}

Status DrmPlaneCommit::detach(const DrmPrimeFramebuffer& frame) const
{
    std::unique_ptr<drmModePlane, decltype(&drmModeFreePlane)> current(
        drmModeGetPlane(m_fd, m_placement.plane), drmModeFreePlane);
    if (!current) return Status::failure(ErrorInfo::ioFailure("drmModeGetPlane on detach", errno));
    // Do not disable a plane that was already detached or replaced by a modeset.
    if (current->fb_id != frame.id() || current->crtc_id != m_placement.crtc) return Status::success();
    auto result = submit(0, true, nullptr);
    return result ? Status::success() : Status::failure(result.error().error);
}

DrmCommitStatus DrmPlaneCommit::submit(unsigned fb, bool changeRoute,
    ffmpeg::graph::MediaPresentationReceipt* receipt) const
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

    // Both ioctls validate state. A sibling hotplug may change shared
    // constraints between TEST_ONLY and the first real commit.
    const auto test = [&] {
        return drmModeAtomicCommit(m_fd, request.get(), flags | DRM_MODE_ATOMIC_TEST_ONLY, nullptr) == 0
            ? 0 : errno;
    };
    const auto rejected = [](int code) {
        return code == EINVAL || code == ERANGE || code == ENOSPC || code == EBUSY;
    };
    if (changeRoute) {
        if (const int code = test(); code != 0)
            return DrmCommitStatus::failure({ErrorInfo::ioFailure("drmModeAtomicCommit TEST_ONLY", code),
                rejected(code) ? Wait::Plane : Wait::None});
    }
    if (drmModeAtomicCommit(m_fd, request.get(), flags, nullptr) != 0) {
        const int code = errno;
        auto error = ErrorInfo::ioFailure("drmModeAtomicCommit", code);
        bool wait = code == EBUSY || code == ENOSPC;
        // Do not downgrade normal flips, teardown, or an unexplained ioctl
        // error. Defer only if this exact route is now also rejected by TEST_ONLY.
        if (changeRoute && fb && (code == EINVAL || code == ERANGE)) {
            const int recheck = test();
            error.message += " TEST_ONLY recheck errno=" + std::to_string(recheck);
            wait = rejected(recheck);
        }
        return DrmCommitStatus::failure({std::move(error), wait ? Wait::Plane : Wait::None});
    }
    if (receipt) receipt->accept();
    return DrmCommitStatus::success();
}
} // namespace media::display
