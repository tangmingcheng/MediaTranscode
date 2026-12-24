#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace media::display {

struct WindowsDesktopMode {
    std::wstring sourceName;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t refreshNumerator;
    std::uint32_t refreshDenominator;
};

struct WindowsConnectorSnapshot {
    std::string port;
    bool connected;
    std::optional<WindowsDesktopMode> active;
};

struct WindowsInventory {
    std::vector<WindowsConnectorSnapshot> connectors;
    std::vector<std::string> errors;
};

WindowsInventory inspectHdmiConnectors();

} // namespace media::display
