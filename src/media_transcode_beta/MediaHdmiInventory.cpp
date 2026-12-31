#include "media_transcode_beta/realtime.h"

#if defined(MT_HAVE_DRM_PRESENTATION)
#include "internal/display/drm/DrmConnectorSnapshot.h"
#elif defined(_WIN32)
#include "internal/display/windows/WindowsConnectorSnapshot.h"
#endif

#include <stdexcept>
#include <memory>
#include <string>
#include <vector>

namespace {
#if defined(MT_HAVE_DRM_PRESENTATION)
mt_beta_hdmi_mode projectMode(const drmModeModeInfo& mode)
{
    const auto [num, den] = media::display::modeRefreshRatio(mode);
    return {mode.hdisplay, mode.vdisplay, num, den};
}
#endif

// Publish views only after allocating stable per-port storage. The native
// snapshot owns the port names and diagnostic strings for the same lifetime.
struct Inventory final : mt_beta_hdmi_inventory {
#if defined(MT_HAVE_DRM_PRESENTATION) || defined(_WIN32)
    decltype(media::display::inspectHdmiConnectors()) native;
    std::vector<mt_beta_hdmi_port> views;
    std::vector<mt_beta_hdmi_mode> activeModes;
    std::vector<std::vector<mt_beta_hdmi_mode>> advertised;
#endif
    std::vector<const char*> diagnostics;
    std::string failure;

    void inspect()
    {
#if defined(MT_HAVE_DRM_PRESENTATION) || defined(_WIN32)
        native = media::display::inspectHdmiConnectors();
        const auto count = native.connectors.size();
        views.resize(count);
        activeModes.resize(count);
        advertised.resize(count);
        for (size_t i = 0; i < count; ++i) {
            const auto& port = native.connectors[i];
            auto& view = views[i];
            view.port_id = port.port.c_str();
#if defined(MT_HAVE_DRM_PRESENTATION)
            view.connection = port.connection == DRM_MODE_CONNECTED ? MT_BETA_HDMI_CONNECTED :
                port.connection == DRM_MODE_DISCONNECTED ? MT_BETA_HDMI_DISCONNECTED : MT_BETA_HDMI_UNKNOWN;
            if (port.active) activeModes[i] = projectMode(*port.active);
            auto& modes = advertised[i];
            modes.reserve(port.modes.size());
            for (const auto& mode : port.modes) modes.push_back(projectMode(mode));
            view.modes_available = 1;
            view.mode_count = modes.size();
            view.modes = modes.empty() ? nullptr : modes.data();
#else
            view.connection = port.connected ? MT_BETA_HDMI_CONNECTED : MT_BETA_HDMI_DISCONNECTED;
            if (port.active) {
                const auto& mode = *port.active;
                const bool valid = mode.refreshNumerator && mode.refreshDenominator;
                activeModes[i] = {mode.width, mode.height, valid ? mode.refreshNumerator : 0u,
                    valid ? mode.refreshDenominator : 0u};
            }
#endif
            if (port.active) view.active = &activeModes[i];
        }
        for (const auto& error : native.errors) diagnostics.push_back(error.c_str());
        ports = views.empty() ? nullptr : views.data();
        port_count = views.size();
#else
        diagnostics.push_back("HDMI enumeration unavailable in this build");
#endif
    }
};
} // namespace

extern "C" mt_beta_status mt_beta_hdmi_enumerate(const mt_beta_hdmi_inventory** inventory)
{
    if (!inventory || *inventory) return MT_BETA_STATUS_INVALID_ARGUMENT;
    try {
        auto result = std::make_unique<Inventory>();
        try {
            result->inspect();
        } catch (const std::runtime_error& error) {
            result->failure = error.what();
            result->diagnostics.push_back(result->failure.c_str());
        }
        result->errors = result->diagnostics.empty() ? nullptr : result->diagnostics.data();
        result->error_count = result->diagnostics.size();
        *inventory = result.release();
        return MT_BETA_STATUS_OK;
    } catch (const std::bad_alloc&) {
        return MT_BETA_STATUS_ALLOCATION_FAILED;
    } catch (...) {
        return MT_BETA_STATUS_INTERNAL_ERROR;
    }
}

extern "C" void mt_beta_hdmi_inventory_release(const mt_beta_hdmi_inventory** inventory)
{
    if (!inventory) return;
    delete static_cast<const Inventory*>(*inventory);
    *inventory = nullptr;
}
