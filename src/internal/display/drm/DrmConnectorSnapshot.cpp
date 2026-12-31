#include "DrmConnectorSnapshot.h"
#include "DrmObjectProperties.h"

#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <memory>
#include <limits>
#include <map>
#include <numeric>
#include <system_error>
#include <unistd.h>
#include <xf86drm.h>

namespace media::display {
namespace {
struct Card final {
    explicit Card(const char* path) : fd(::open(path, O_RDONLY | O_CLOEXEC)) {}
    ~Card() { if (fd >= 0) ::close(fd); }
    Card(const Card&) = delete;
    Card& operator=(const Card&) = delete;
    const int fd;
};

void inspectCard(const std::filesystem::path& device, DrmInventory& inventory)
{
    const auto path = "/dev/dri/" + device.filename().string();
    auto report = [&](const char* operation, int error, unsigned id = 0) {
        inventory.errors.push_back(path + " " + operation + " id=" + std::to_string(id)
            + " errno=" + std::to_string(error) + " " + std::generic_category().message(error));
    };
    std::lock_guard access(drmPrimaryAccess());
    Card card(path.c_str());
    if (card.fd < 0) return report("open", errno);
    std::unique_ptr<drmModeRes, decltype(&drmModeFreeResources)> resources(
        drmModeGetResources(card.fd), drmModeFreeResources);
    if (!resources) {
        // Render-only accelerators also expose primary nodes.
        if (errno == EOPNOTSUPP || errno == ENOTTY) return;
        return report("drmModeGetResources", errno);
    }
    // Ask for unfiltered timing metadata on this inspection fd only.
    for (const auto cap : {DRM_CLIENT_CAP_ASPECT_RATIO, DRM_CLIENT_CAP_STEREO_3D,
                           DRM_CLIENT_CAP_ATOMIC}) {
        if (drmSetClientCap(card.fd, cap, 1) != 0)
            report("drmSetClientCap", errno, cap);
    }
    std::unique_ptr<drmModePlaneRes, decltype(&drmModeFreePlaneResources)> planes(
        drmModeGetPlaneResources(card.fd), drmModeFreePlaneResources);
    if (!planes) report("drmModeGetPlaneResources", errno);
    std::vector<std::unique_ptr<drmModePlane, decltype(&drmModeFreePlane)>> planeFacts;
    if (planes) {
        for (unsigned i = 0; i < planes->count_planes; ++i) {
            const auto id = planes->planes[i];
            std::unique_ptr<drmModePlane, decltype(&drmModeFreePlane)> plane(
                drmModeGetPlane(card.fd, id), drmModeFreePlane);
            if (!plane) report("drmModeGetPlane", errno, id);
            else planeFacts.emplace_back(std::move(plane));
        }
    }
    struct Controller {
        bool idle{};
        unsigned encoders{};
        std::optional<drmModeModeInfo> mode;
    };
    std::map<unsigned, Controller> controllers;
    for (int i = 0; i < resources->count_crtcs; ++i) {
        const auto id = resources->crtcs[i];
        auto& controller = controllers[id];
        auto props = readDrmProperties(card.fd, id, DRM_MODE_OBJECT_CRTC);
        if (!props) {
            inventory.errors.push_back(path + " CRTC " + std::to_string(id) + " " + props.error().describe());
            continue;
        }
        const auto& values = props.value();
        if (!values.contains("ACTIVE") || !values.contains("MODE_ID")) {
            inventory.errors.push_back(path + " missing atomic CRTC properties on " + std::to_string(id));
            continue;
        }
        const bool active = values.at("ACTIVE").value != 0;
        controller.idle = !active && !values.at("MODE_ID").value;
        if (!active) continue;
        std::unique_ptr<drmModeCrtc, decltype(&drmModeFreeCrtc)> crtc(
            drmModeGetCrtc(card.fd, id), drmModeFreeCrtc);
        if (!crtc) report("drmModeGetCrtc", errno, id);
        else if (crtc->mode_valid) controller.mode = crtc->mode;
    }
    std::map<unsigned, drmModeEncoder> encoders;
    for (int i = 0; i < resources->count_encoders; ++i) {
        const auto id = resources->encoders[i];
        std::unique_ptr<drmModeEncoder, decltype(&drmModeFreeEncoder)> encoder(
            drmModeGetEncoder(card.fd, id), drmModeFreeEncoder);
        if (!encoder) {
            report("drmModeGetEncoder", errno, id);
            continue;
        }
        encoders.emplace(id, *encoder);
        if (encoder->crtc_id) {
            auto& controller = controllers[encoder->crtc_id];
            ++controller.encoders;
            controller.idle = false;
        }
    }
    std::vector<std::optional<std::uint64_t>> positions(planeFacts.size());
    std::vector<std::optional<std::uint64_t>> types(planeFacts.size());
    for (std::size_t i = 0; i < planeFacts.size(); ++i) {
        const auto& plane = planeFacts[i];
        if (plane->crtc_id) controllers[plane->crtc_id].idle = false;
        auto props = readDrmProperties(card.fd, plane->plane_id, DRM_MODE_OBJECT_PLANE);
        if (!props) {
            inventory.errors.push_back(path + " plane " + std::to_string(plane->plane_id) +
                " " + props.error().describe());
            continue;
        }
        const auto& values = props.value();
        if (values.contains("zpos")) positions[i] = values.at("zpos").value;
        if (values.contains("type")) types[i] = values.at("type").value;
    }
    const auto bus = std::filesystem::canonical(device / "device").string();
    for (int i = 0; i < resources->count_connectors; ++i) {
        const auto id = resources->connectors[i];
        std::unique_ptr<drmModeConnector, decltype(&drmModeFreeConnector)> c(
            drmModeGetConnectorCurrent(card.fd, id), drmModeFreeConnector);
        if (!c) {
            report("drmModeGetConnectorCurrent", errno, id);
            continue;
        }
        if (c->connector_type != DRM_MODE_CONNECTOR_HDMIA &&
            c->connector_type != DRM_MODE_CONNECTOR_HDMIB) continue;
        const auto name = c->connector_type == DRM_MODE_CONNECTOR_HDMIA ? "HDMI-A-" : "HDMI-B-";
        auto& port = inventory.connectors.emplace_back(DrmConnectorSnapshot{
            path, bus + "/" + name + std::to_string(c->connector_type_id),
            id, c->connection, {}, {}, 0, false, {}});
        if (c->count_modes > 0)
            port.modes.assign(c->modes, c->modes + c->count_modes);
        unsigned possible = 0;
        for (int j = 0; j < c->count_encoders; ++j) {
            const auto found = encoders.find(c->encoders[j]);
            if (found == encoders.end()) {
                inventory.errors.push_back(path + " missing encoder " + std::to_string(c->encoders[j]));
                continue;
            }
            possible |= found->second.possible_crtcs;
            if (found->first == c->encoder_id) port.activeCrtcId = found->second.crtc_id;
        }
        // Both masks use the resource array index, never the kernel object ID.
        for (int j = 0; j < resources->count_crtcs && j < std::numeric_limits<unsigned>::digits; ++j) {
            const unsigned mask = 1u << j;
            for (std::size_t k = 0; k < planeFacts.size(); ++k) {
                const auto& plane = planeFacts[k];
                if (!(possible & mask & plane->possible_crtcs)) continue;
                auto& route = port.routes.emplace_back(DrmPlaneRoute{
                    resources->crtcs[j], plane->plane_id, plane->crtc_id, controllers.at(resources->crtcs[j]).idle,
                    types[k], positions[k], {}});
                if (plane->count_formats)
                    route.formats.assign(plane->formats, plane->formats + plane->count_formats);
            }
        }
        if (port.activeCrtcId) {
            const auto& current = controllers.at(port.activeCrtcId);
            port.active = current.mode;
            port.cloned = current.encoders > 1;
        }
    }
}
} // namespace

std::pair<std::uint64_t, std::uint64_t> modeRefreshRatio(const drmModeModeInfo& mode) noexcept
{
    // Keep the DRM timing ratio before drm_mode_vrefresh rounds to integer Hz.
    std::uint64_t numerator = std::uint64_t{mode.clock} * 1000;
    std::uint64_t denominator = std::uint64_t{mode.htotal} * mode.vtotal;
    if (mode.flags & DRM_MODE_FLAG_INTERLACE) numerator *= 2;
    if (mode.flags & DRM_MODE_FLAG_DBLSCAN) denominator *= 2;
    if (mode.vscan > 1) denominator *= mode.vscan;

    if (!numerator || !denominator) return {};
    const auto divisor = std::gcd(numerator, denominator);
    return {numerator / divisor, denominator / divisor};
}

std::mutex& drmPrimaryAccess()
{
    static std::mutex access;
    return access;
}

DrmInventory inspectHdmiConnectors()
{
    DrmInventory inventory;
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/drm")) {
        const auto name = entry.path().filename().string();
        if (!name.starts_with("card") || name.size() == 4 ||
            name.find_first_not_of("0123456789", 4) != std::string::npos) continue;
        try {
            inspectCard(entry.path(), inventory);
        } catch (const std::filesystem::filesystem_error& e) {
            inventory.errors.emplace_back(e.what());
        }
    }
    return inventory;
}
} // namespace media::display
