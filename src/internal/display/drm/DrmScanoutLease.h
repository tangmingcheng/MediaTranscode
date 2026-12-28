#pragma once

#include "DrmPlaneCommit.h"
#include "internal/graph/model/MediaPresentationWait.h"

#include <memory>
#include <mutex>
#include <utility>

namespace media::display {
class DrmPortLease;

struct DrmScanoutFailure {
    ErrorInfo error;
    ffmpeg::graph::MediaPresentationWait wait;
};

// Runtime reservation, distinct from the physical port lock held while unplugged.
// The last active scanout releases the card master after all its FBs retire.
class DrmScanoutLease final {
public:
    static Result<std::unique_ptr<DrmScanoutLease>, DrmScanoutFailure> acquire(
        const DrmPortLease& port, int width, int height, unsigned format);
    DrmScanoutLease(const DrmScanoutLease&) = delete;
    DrmScanoutLease& operator=(const DrmScanoutLease&) = delete;
    ~DrmScanoutLease();

    int fd() const noexcept;
    std::mutex& imports() const noexcept;
    const DrmPlanePlacement& placement() const noexcept { return m_placement; }

private:
    struct Registry;
    struct Master;
    DrmScanoutLease(std::shared_ptr<Registry> registry, DrmPlanePlacement placement)
        : m_registry(std::move(registry)), m_placement(placement) {}
    std::shared_ptr<Registry> m_registry;
    DrmPlanePlacement m_placement;
    Master* m_master{};
};
} // namespace media::display
