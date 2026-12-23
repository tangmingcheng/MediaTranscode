#include "DrmConnectorSnapshot.h"

#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <memory>
#include <limits>
#include <string_view>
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
                           DRM_CLIENT_CAP_UNIVERSAL_PLANES}) {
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
    std::vector<std::optional<std::uint64_t>> positions(planeFacts.size());
    for (std::size_t i = 0; i < planeFacts.size(); ++i) {
        const auto id = planeFacts[i]->plane_id;
        std::unique_ptr<drmModeObjectProperties, decltype(&drmModeFreeObjectProperties)> props(
            drmModeObjectGetProperties(card.fd, id, DRM_MODE_OBJECT_PLANE), drmModeFreeObjectProperties);
        if (!props) {
            report("drmModeObjectGetProperties", errno, id);
            continue;
        }
        for (unsigned k = 0; k < props->count_props; ++k) {
            std::unique_ptr<drmModePropertyRes, decltype(&drmModeFreeProperty)> prop(
                drmModeGetProperty(card.fd, props->props[k]), drmModeFreeProperty);
            if (!prop) {
                report("drmModeGetProperty", errno, props->props[k]);
                continue;
            }
            if (std::string_view(prop->name) == "zpos") {
                positions[i] = props->prop_values[k];
                break;
            }
        }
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
            id, c->connection, {}, {}, 0, {}});
        if (c->count_modes > 0)
            port.modes.assign(c->modes, c->modes + c->count_modes);
        unsigned possible = 0;
        for (int j = 0; j < c->count_encoders; ++j) {
            const auto encoderId = c->encoders[j];
            std::unique_ptr<drmModeEncoder, decltype(&drmModeFreeEncoder)> encoder(
                drmModeGetEncoder(card.fd, encoderId), drmModeFreeEncoder);
            if (!encoder) {
                report("drmModeGetEncoder", errno, encoderId);
                continue;
            }
            possible |= encoder->possible_crtcs;
            if (encoderId == c->encoder_id) port.activeCrtcId = encoder->crtc_id;
        }
        // Both masks use the resource array index, never the kernel object ID.
        for (int j = 0; j < resources->count_crtcs && j < std::numeric_limits<unsigned>::digits; ++j) {
            const unsigned mask = 1u << j;
            for (std::size_t k = 0; k < planeFacts.size(); ++k) {
                const auto& plane = planeFacts[k];
                if (!(possible & mask & plane->possible_crtcs)) continue;
                auto& route = port.routes.emplace_back(DrmPlaneRoute{
                    resources->crtcs[j], plane->plane_id, plane->crtc_id, positions[k], {}});
                if (plane->count_formats)
                    route.formats.assign(plane->formats, plane->formats + plane->count_formats);
            }
        }
        if (!port.activeCrtcId) continue;
        std::unique_ptr<drmModeCrtc, decltype(&drmModeFreeCrtc)> crtc(
            drmModeGetCrtc(card.fd, port.activeCrtcId), drmModeFreeCrtc);
        if (!crtc) report("drmModeGetCrtc", errno, port.activeCrtcId);
        else if (crtc->mode_valid) port.active = crtc->mode;
    }
}
} // namespace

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
