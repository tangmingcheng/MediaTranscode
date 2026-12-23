#pragma once

#include <xf86drmMode.h>
#include <optional>
#include <string>
#include <vector>

namespace media::display {

struct DrmConnectorSnapshot {
    std::string card;
    std::string port;
    unsigned connectorId;
    drmModeConnection connection;
    std::vector<drmModeModeInfo> modes;
    std::optional<drmModeModeInfo> active;
};

struct DrmInventory {
    std::vector<DrmConnectorSnapshot> connectors;
    std::vector<std::string> errors;
};

// Kernel object IDs belong to this snapshot only.
DrmInventory inspectHdmiConnectors();

} // namespace media::display
