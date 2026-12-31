#pragma once

#include "DrmScanoutPlanner.h"

#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace media::display {
class DrmPortLease;

// Runtime reservation, distinct from the physical port lock held while unplugged.
// The last active scanout releases the card master after all its FBs retire.
class DrmScanoutLease final {
    struct Registry;
    struct Master;
public:
    class PlanningCards final {
    public:
        static Result<std::unique_ptr<PlanningCards>> acquire(std::span<const std::string> ports);
        Status probe(DrmPortLease& port);
        ~PlanningCards();
        PlanningCards(const PlanningCards&) = delete;
        PlanningCards& operator=(const PlanningCards&) = delete;
    private:
        PlanningCards() : m_registry(sharedRegistry()) {}
        std::shared_ptr<Registry> m_registry;
        std::vector<Master*> m_cards;
    };

    static Result<std::unique_ptr<DrmScanoutLease>, DrmScanoutFailure> acquire(
        DrmPortLease& port, int width, int height, unsigned format);
    DrmScanoutLease(const DrmScanoutLease&) = delete;
    DrmScanoutLease& operator=(const DrmScanoutLease&) = delete;
    ~DrmScanoutLease();

    int fd() const noexcept;
    std::mutex& imports() const noexcept;
    const DrmPlanePlacement& placement() const noexcept { return m_placement; }

private:
    static std::shared_ptr<Registry> sharedRegistry();
    DrmScanoutLease(std::shared_ptr<Registry> registry, DrmPlanePlacement placement)
        : m_registry(std::move(registry)), m_placement(placement) {}
    std::shared_ptr<Registry> m_registry;
    DrmPlanePlacement m_placement;
    Master* m_master{};
};
} // namespace media::display
