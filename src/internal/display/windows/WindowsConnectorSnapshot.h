#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace media::display {

struct WindowsDesktopMode {
    bool operator==(const WindowsDesktopMode&) const = default;
    std::wstring sourceName;
    std::int32_t desktopX;
    std::int32_t desktopY;
    std::uint32_t desktopWidth;
    std::uint32_t desktopHeight;
    bool cloned;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t refreshNumerator;
    std::uint32_t refreshDenominator;
};

// Snapshot-local identity for DXGI lookup. Never persist across boots.
struct WindowsAdapterId {
    std::uint32_t low;
    std::int32_t high;
};

struct WindowsConnectorSnapshot {
    WindowsAdapterId adapter;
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
