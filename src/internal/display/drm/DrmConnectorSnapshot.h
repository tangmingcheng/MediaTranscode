#pragma once

#include <xf86drmMode.h>
#include <optional>
#include <mutex>
#include <cstdint>
#include <string>
#include <vector>

namespace media::display {

struct DrmPlaneRoute {
    unsigned crtcId;
    unsigned planeId;
    unsigned boundCrtcId;
    bool idleCrtc;
    std::optional<std::uint64_t> planeType;
    std::optional<std::uint64_t> zPosition;
    std::vector<unsigned> formats;
};

struct DrmConnectorSnapshot {
    std::string card;
    std::string port;
    unsigned connectorId;
    drmModeConnection connection;
    std::vector<drmModeModeInfo> modes;
    std::optional<drmModeModeInfo> active;
    unsigned activeCrtcId;
    bool cloned;
    std::vector<DrmPlaneRoute> routes;
};

struct DrmInventory {
    std::vector<DrmConnectorSnapshot> connectors;
    std::vector<std::string> errors;
};

// Even a read-only primary node can become master until it closes.
std::mutex& drmPrimaryAccess();

// Kernel object IDs belong to this snapshot only.
DrmInventory inspectHdmiConnectors();

} // namespace media::display
