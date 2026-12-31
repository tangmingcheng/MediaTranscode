#include "DrmScanoutLease.h"
#include "DrmPortLease.h"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <map>
#include <vector>
#include <unistd.h>
#include <xf86drm.h>

namespace media::display {
using Wait = ffmpeg::graph::MediaPresentationWait;
struct DrmScanoutLease::Master {
    explicit Master(const std::string& card)
        : path(card), fd(::open(path.c_str(), O_RDWR | O_CLOEXEC)) {}
    Master(const Master&) = delete;
    Master& operator=(const Master&) = delete;
    ~Master() { if (fd >= 0) ::close(fd); }

    Result<void, DrmScanoutFailure> activate()
    {
        using Activation = Result<void, DrmScanoutFailure>;
        if (!reservations.empty()) return Activation::success();
        // Authentication alone does not establish ownership on vendor kernels.
        if (drmSetMaster(fd) != 0) {
            const int error = errno;
            return Activation::failure({ErrorInfo::ioFailure("dedicated HDMI requires DRM master", error),
                error == EBUSY ? Wait::DisplayOwner : Wait::None});
        }
        if (drmSetClientCap(fd, DRM_CLIENT_CAP_ASPECT_RATIO, 1) != 0)
            return Activation::failure({ErrorInfo::ioFailure("enable DRM mode aspect metadata", errno), Wait::None});
        if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0)
            return Activation::failure({ErrorInfo::ioFailure("enable DRM atomic modesetting", errno), Wait::None});
        return Activation::success();
    }

    const std::string path;
    const int fd;
    std::mutex imports;
    std::size_t planners = 0;
    std::vector<DrmPlanePlacement> reservations;
};

struct DrmScanoutLease::Registry {
    std::mutex mutex;
    std::map<std::string, std::unique_ptr<Master>> cards;

    void releaseUnused(const Master& master)
    {
        if (master.planners == 0 && master.reservations.empty())
            cards.erase(cards.find(master.path));
    }
};

std::shared_ptr<DrmScanoutLease::Registry> DrmScanoutLease::sharedRegistry()
{
    static const auto shared = std::make_shared<Registry>();
    return shared;
}

// Keep the primary open between independent connector snapshots. Rockchip
// restores fbdev on lastclose. Never reuse the inventory for a routing decision.
Result<std::unique_ptr<DrmScanoutLease::PlanningCards>>
DrmScanoutLease::PlanningCards::acquire(std::span<const std::string> ports)
{
    using Batch = Result<std::unique_ptr<PlanningCards>>;
    auto batch = std::unique_ptr<PlanningCards>(new PlanningCards);
    const auto inventory = inspectHdmiConnectors();
    batch->m_cards.reserve(inventory.connectors.size());
    std::lock_guard lock(batch->m_registry->mutex);
    for (const auto& port : inventory.connectors) {
        if (port.connection != DRM_MODE_CONNECTED ||
            std::ranges::find(ports, port.port) == ports.end()) continue;
        auto card = batch->m_registry->cards.find(port.card);
        if (card == batch->m_registry->cards.end()) {
            std::lock_guard access(drmPrimaryAccess());
            auto opened = std::make_unique<Master>(port.card);
            if (opened->fd < 0)
                return Batch::failure(ErrorInfo::ioFailure("open planning KMS card", errno));
            card = batch->m_registry->cards.emplace(port.card, std::move(opened)).first;
        }
        auto* master = card->second.get();
        if (std::ranges::find(batch->m_cards, master) != batch->m_cards.end()) continue;
        batch->m_cards.push_back(master);
        ++master->planners;
    }
    return Batch::success(std::move(batch));
}

Status DrmScanoutLease::PlanningCards::probe(DrmPortLease& port)
{
    auto current = port.snapshot();
    if (!current) return Status::failure(current.error());
    if (current.value().connection == DRM_MODE_DISCONNECTED) return Status::success();
    std::lock_guard lock(m_registry->mutex);
    const auto found = std::ranges::find(m_cards, current.value().card, &Master::path);
    // A connection after inventory is probed during the final scanout acquisition.
    if (found == m_cards.end()) return Status::success();
    auto& card = **found;
    {
        std::lock_guard access(drmPrimaryAccess());
        if (auto active = card.activate(); !active) return Status::failure(active.error().error);
    }
    return port.probeModes(card.fd, current.value().connectorId);
}

DrmScanoutLease::PlanningCards::~PlanningCards()
{
    std::lock_guard lock(m_registry->mutex);
    for (auto* card : m_cards) {
        --card->planners;
        m_registry->releaseUnused(*card);
    }
}

Result<std::unique_ptr<DrmScanoutLease>, DrmScanoutFailure> DrmScanoutLease::acquire(
    DrmPortLease& port, int width, int height, unsigned format)
{
    using Lease = Result<std::unique_ptr<DrmScanoutLease>, DrmScanoutFailure>;
    auto found = port.snapshot();
    if (!found) return Lease::failure({found.error(), Wait::None});
    if (found.value().connection == DRM_MODE_DISCONNECTED) return Lease::success(nullptr);
    const auto& path = found.value().card;
    const auto registry = sharedRegistry();
    std::lock_guard lock(registry->mutex);
    auto existing = registry->cards.find(path);
    std::unique_ptr<Master> opened;
    std::unique_lock access(drmPrimaryAccess());
    if (existing == registry->cards.end()) {
        opened = std::make_unique<Master>(path);
        if (opened->fd < 0) return Lease::failure({ErrorInfo::ioFailure("open KMS card", errno), Wait::None});
    }
    auto& master = opened ? *opened : *existing->second;
    if (auto status = master.activate(); !status) return Lease::failure(status.error());
    access.unlock();
    if (auto refreshed = port.probeModes(master.fd, found.value().connectorId); !refreshed)
        return Lease::failure({refreshed.error(), Wait::None});
    auto snapshot = port.snapshot();
    if (!snapshot) return Lease::failure({snapshot.error(), Wait::None});
    if (snapshot.value().card != path || snapshot.value().connectorId != found.value().connectorId)
        return Lease::failure({ErrorInfo::hardwareUnavailable("KMS card changed during reservation"), Wait::None});
    if (snapshot.value().connection == DRM_MODE_DISCONNECTED) return Lease::success(nullptr);
    auto placement = DrmScanoutPlanner::plan(master.fd, snapshot.value(), width, height, format, master.reservations);
    if (!placement) return Lease::failure(placement.error());

    auto lease = std::unique_ptr<DrmScanoutLease>(new DrmScanoutLease(registry, placement.value()));
    master.reservations.push_back(placement.value());
    if (opened) registry->cards.emplace(path, std::move(opened));
    lease->m_master = &master;
    return Lease::success(std::move(lease));
}

int DrmScanoutLease::fd() const noexcept { return m_master->fd; }
std::mutex& DrmScanoutLease::imports() const noexcept { return m_master->imports; }

DrmScanoutLease::~DrmScanoutLease()
{
    if (!m_master) return;
    std::lock_guard lock(m_registry->mutex);
    std::erase_if(m_master->reservations, [&](const auto& route) { return route.plane == m_placement.plane; });
    m_registry->releaseUnused(*m_master);
}
} // namespace media::display
