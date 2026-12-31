#if defined(_WIN32)
#include "internal/display/windows/CudaD3D11Textures.h"
#else
#include "internal/display/drm/DrmConnectorSnapshot.h"
#endif
#include <iostream>
#include <numeric>

namespace {
#if defined(_WIN32)
template<typename T>
void printProbe(const char* label, const media::Result<T>& probe)
{
    std::cout << ' ' << label << '=';
    if (probe) std::cout << probe.value();
    else std::cout << "unavailable (" << probe.error().describe() << ')';
}

void printConnector(const media::display::WindowsConnectorSnapshot& port)
{
    std::cout << "port_id=" << port.port
              << " state=" << (port.connected ? "connected" : "disconnected")
              << " desktop=" << (port.active ? "active" : "inactive");
    if (port.active) {
        const auto& mode = *port.active;
        std::cout << " active=" << mode.width << 'x' << mode.height
                  << " refresh_hz=" << mode.refreshNumerator << '/' << mode.refreshDenominator;
    }
    auto device = media::display::D3D11PresentationDevice::open(port.adapter);
    if (device) {
        std::cout << " d3d11=available";
        auto cuda = device.value().cudaDevice();
        printProbe("cuda_device", cuda);
        printProbe("sample_r8", device.value().supportsTextureSampling(DXGI_FORMAT_R8_UNORM));
        printProbe("sample_rg8", device.value().supportsTextureSampling(DXGI_FORMAT_R8G8_UNORM));
        if (cuda) printProbe("nv12_block_mapping", media::display::CudaD3D11Textures::probeNv12Mapping(device.value()));
    } else {
        std::cout << " d3d11=unavailable (" << device.error().describe() << ')';
    }
    std::cout << '\n';
}
#else
void printMode(const drmModeModeInfo& mode)
{
    std::cout << mode.hdisplay << 'x' << mode.vdisplay
              << " refresh_hz=" << mode.vrefresh << " clock_khz=" << mode.clock
              << " totals=" << mode.htotal << 'x' << mode.vtotal
              << " flags=" << mode.flags;
    // Keep the DRM timing ratio before drm_mode_vrefresh rounds to integer Hz.
    std::uint64_t numerator = std::uint64_t{mode.clock} * 1000;
    std::uint64_t denominator = std::uint64_t{mode.htotal} * mode.vtotal;
    if (mode.flags & DRM_MODE_FLAG_INTERLACE) numerator *= 2;
    if (mode.flags & DRM_MODE_FLAG_DBLSCAN) denominator *= 2;
    if (mode.vscan > 1) denominator *= mode.vscan;

    std::cout << " timing_hz=";
    if (numerator && denominator) {
        const auto divisor = std::gcd(numerator, denominator);
        std::cout << numerator / divisor << '/' << denominator / divisor;
    } else {
        std::cout << "unknown";
    }
}

void printConnector(const media::display::DrmConnectorSnapshot& port)
{
    std::cout << "port_id=" << port.port << " card=" << port.card << " connector=" << port.connectorId
              << " state=" << (port.connection == DRM_MODE_CONNECTED ? "connected" :
                  port.connection == DRM_MODE_DISCONNECTED ? "disconnected" : "unknown")
              << " modes=" << port.modes.size() << " crtc=" << port.activeCrtcId
              << " cloned=" << port.cloned;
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
                  << " crtc_idle=" << route.idleCrtc
                  << " plane_type=" << (route.planeType ? std::to_string(*route.planeType) : "unknown")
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
#endif
}

int main() try
{
    const auto inventory = media::display::inspectHdmiConnectors();
    for (const auto& port : inventory.connectors) printConnector(port);
    if (inventory.connectors.empty() && inventory.errors.empty())
        std::cout << "No HDMI connectors reported by the display driver.\n";
    for (const auto& error : inventory.errors) std::cerr << error << '\n';
    return inventory.errors.empty() ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
