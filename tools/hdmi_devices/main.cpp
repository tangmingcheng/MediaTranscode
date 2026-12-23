#include "internal/display/drm/DrmConnectorSnapshot.h"
#include <iostream>

namespace {
void printMode(const drmModeModeInfo& mode)
{
    std::cout << mode.hdisplay << 'x' << mode.vdisplay
              << " refresh_hz=" << mode.vrefresh << " clock_khz=" << mode.clock
              << " totals=" << mode.htotal << 'x' << mode.vtotal
              << " flags=" << mode.flags;
}
}

int main() try
{
    const auto inventory = media::display::inspectHdmiConnectors();
    for (const auto& port : inventory.connectors) {
        std::cout << "port_id=" << port.port << " card=" << port.card << " connector=" << port.connectorId
                  << " state=" << (port.connection == DRM_MODE_CONNECTED ? "connected" :
                      port.connection == DRM_MODE_DISCONNECTED ? "disconnected" : "unknown")
                  << " modes=" << port.modes.size() << " crtc=" << port.activeCrtcId;
        if (port.active) {
            std::cout << " active=";
            printMode(*port.active);
        }
        std::cout << '\n';
        for (const auto& mode : port.modes) {
            std::cout << "  ";
            printMode(mode);
            if (mode.type & DRM_MODE_TYPE_PREFERRED) std::cout << " preferred";
            std::cout << '\n';
        }
        for (const auto& route : port.routes) {
            std::cout << "  candidate_crtc=" << route.crtcId << " plane=" << route.planeId
                      << " bound_crtc=" << route.boundCrtcId << " zpos="
                      << (route.zPosition ? std::to_string(*route.zPosition) : "unknown") << " formats=";
            for (auto format : route.formats) {
                for (unsigned shift : {0u, 8u, 16u, 24u})
                    std::cout << static_cast<char>((format >> shift) & 0x7f);
                std::cout << ' ';
            }
            std::cout << '\n';
        }
    }
    for (const auto& error : inventory.errors) std::cerr << error << '\n';
    return inventory.errors.empty() ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
