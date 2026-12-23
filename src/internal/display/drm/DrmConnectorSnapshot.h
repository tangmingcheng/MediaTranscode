#pragma once

#include <xf86drmMode.h>
#include <optional>
#include <cstdint>
#include <string>
#include <vector>

namespace media::display {

struct DrmPlaneRoute {
    unsigned crtcId;
    unsigned planeId;
    unsigned boundCrtcId;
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
    std::vector<DrmPlaneRoute> routes;
};

struct DrmInventory {
    std::vector<DrmConnectorSnapshot> connectors;
    std::vector<std::string> errors;
};

// Kernel object IDs belong to this snapshot only.
DrmInventory inspectHdmiConnectors();

} // namespace media::display
