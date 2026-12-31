#include "internal/display/windows/WindowsConnectorSnapshot.h"

#include <windows.h>
#include <algorithm>
#include <set>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <utility>

namespace media::display {
namespace {

struct Topology {
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
};

Topology queryTopology()
{
    Topology topology;
    for (;;) {
        UINT32 paths{}, modes{};
        auto status = GetDisplayConfigBufferSizes(QDC_ALL_PATHS, &paths, &modes);
        if (status != ERROR_SUCCESS)
            throw std::system_error(status, std::system_category(), "GetDisplayConfigBufferSizes");
        topology.paths.resize(paths);
        topology.modes.resize(modes);
        status = QueryDisplayConfig(QDC_ALL_PATHS, &paths, topology.paths.data(),
                                    &modes, topology.modes.data(), nullptr);
        if (status == ERROR_INSUFFICIENT_BUFFER) continue;
        if (status != ERROR_SUCCESS)
            throw std::system_error(status, std::system_category(), "QueryDisplayConfig");
        topology.paths.resize(paths);
        topology.modes.resize(modes);
        return topology;
    }
}

template<class Info>
Info deviceInfo(DISPLAYCONFIG_DEVICE_INFO_TYPE type, LUID adapter, UINT32 id)
{
    Info info{};
    info.header = {type, sizeof(Info), adapter, id};
    const auto status = DisplayConfigGetDeviceInfo(&info.header);
    if (status != ERROR_SUCCESS)
        throw std::system_error(status, std::system_category(),
                                "DisplayConfigGetDeviceInfo type=" + std::to_string(type));
    return info;
}

// Keep the adapter interface path reversible and safe as one CLI token.
// Neither the monitor EDID nor a boot-local adapter LUID identifies a socket.
std::string portId(const std::wstring& path, UINT32 instance)
{
    if (path.empty()) throw std::runtime_error("HDMI adapter device path is empty");
    std::string result = "win-hdmi-" + std::to_string(instance) + "-";
    constexpr char hex[] = "0123456789ABCDEF";
    for (wchar_t c : path) {
        if (c >= L'a' && c <= L'z') c -= L'a' - L'A';
        if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'-' || c == L'_') {
            result += static_cast<char>(c);
        } else {
            result += '~';
            for (int shift = 12; shift >= 0; shift -= 4)
                result += hex[(c >> shift) & 15];
        }
    }
    return result;
}

WindowsDesktopMode activeMode(const Topology& topology, const DISPLAYCONFIG_PATH_INFO& path)
{
    const auto& target = path.targetInfo;
    const auto& source = path.sourceInfo;
    if (target.modeInfoIdx >= topology.modes.size())
        throw std::runtime_error("Active HDMI target has no signal mode");
    const auto& mode = topology.modes[target.modeInfoIdx];
    if (mode.infoType != DISPLAYCONFIG_MODE_INFO_TYPE_TARGET || mode.id != target.id ||
        mode.adapterId.HighPart != target.adapterId.HighPart || mode.adapterId.LowPart != target.adapterId.LowPart)
        throw std::runtime_error("HDMI target mode identity mismatch");
    const auto& signal = mode.targetMode.targetVideoSignalInfo;
    if (!signal.activeSize.cx || !signal.activeSize.cy || !signal.vSyncFreq.Numerator || !signal.vSyncFreq.Denominator)
        throw std::runtime_error("Incomplete HDMI signal timing");
    const auto name = deviceInfo<DISPLAYCONFIG_SOURCE_DEVICE_NAME>(
        DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, source.adapterId, source.id);
    if (!name.viewGdiDeviceName[0]) throw std::runtime_error("Missing HDMI desktop source name");
    if (source.modeInfoIdx >= topology.modes.size())
        throw std::runtime_error("Active HDMI target has no desktop mode");
    const auto& desktop = topology.modes[source.modeInfoIdx];
    if (desktop.infoType != DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE || desktop.id != source.id ||
        desktop.adapterId.HighPart != source.adapterId.HighPart ||
        desktop.adapterId.LowPart != source.adapterId.LowPart ||
        !desktop.sourceMode.width || !desktop.sourceMode.height)
        throw std::runtime_error("Invalid HDMI desktop source geometry");
    const auto shared = std::count_if(topology.paths.begin(), topology.paths.end(), [&](const auto& other) {
        return (other.flags & DISPLAYCONFIG_PATH_ACTIVE) && other.sourceInfo.id == source.id &&
            other.sourceInfo.adapterId.HighPart == source.adapterId.HighPart &&
            other.sourceInfo.adapterId.LowPart == source.adapterId.LowPart;
    });
    const auto& area = desktop.sourceMode;
    return {name.viewGdiDeviceName, area.position.x, area.position.y, area.width, area.height,
            shared > 1, signal.activeSize.cx, signal.activeSize.cy,
            signal.vSyncFreq.Numerator, signal.vSyncFreq.Denominator};
}

} // namespace

WindowsInventory inspectHdmiConnectors()
{
    WindowsInventory inventory;
    const auto topology = queryTopology();
    std::set<std::tuple<LONG, DWORD, UINT32>> targets;
    std::set<std::string> ports;
    std::set<std::string> ambiguous;
    for (const auto& path : topology.paths) {
        const auto& target = path.targetInfo;
        if (target.outputTechnology != DISPLAYCONFIG_OUTPUT_TECHNOLOGY_HDMI) continue;
        // QDC_ALL_PATHS lists active paths first and can repeat a target for many sources.
        if (!targets.emplace(target.adapterId.HighPart, target.adapterId.LowPart, target.id).second) continue;
        try {
            const auto adapter = deviceInfo<DISPLAYCONFIG_ADAPTER_NAME>(
                DISPLAYCONFIG_DEVICE_INFO_GET_ADAPTER_NAME, target.adapterId, 0);
            const auto name = deviceInfo<DISPLAYCONFIG_TARGET_DEVICE_NAME>(
                DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, target.adapterId, target.id);
            if (name.outputTechnology != DISPLAYCONFIG_OUTPUT_TECHNOLOGY_HDMI)
                throw std::runtime_error("HDMI target technology changed during enumeration");
            auto port = portId(adapter.adapterDevicePath, name.connectorInstance);
            if (!ports.insert(port).second) {
                ambiguous.insert(port);
                throw std::runtime_error("Ambiguous HDMI connector instance");
            }
            WindowsConnectorSnapshot snapshot{{target.adapterId.LowPart, target.adapterId.HighPart},
                                              std::move(port), target.targetAvailable != FALSE, std::nullopt};
            if (path.flags & DISPLAYCONFIG_PATH_ACTIVE)
                snapshot.active = activeMode(topology, path);
            inventory.connectors.push_back(std::move(snapshot));
        } catch (const std::runtime_error& error) {
            inventory.errors.push_back("HDMI target " + std::to_string(target.id) + ": " + error.what());
        }
    }
    std::erase_if(inventory.connectors, [&](const auto& item) { return ambiguous.contains(item.port); });
    return inventory;
}

} // namespace media::display
