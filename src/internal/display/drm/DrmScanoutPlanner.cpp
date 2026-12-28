#include "DrmScanoutPlanner.h"
#include "DrmObjectProperties.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace media::display {
namespace {
using Wait = ffmpeg::graph::MediaPresentationWait;
using Activation = Result<DrmModeActivation, DrmScanoutFailure>;

Activation planActivation(int fd, const DrmConnectorSnapshot& port, unsigned crtc,
                          const drmModeModeInfo& mode)
{
    auto output = readDrmProperties(fd, port.connectorId, DRM_MODE_OBJECT_CONNECTOR);
    if (!output) return Activation::failure({output.error(), Wait::None});
    auto controller = readDrmProperties(fd, crtc, DRM_MODE_OBJECT_CRTC);
    if (!controller) return Activation::failure({controller.error(), Wait::None});
    const auto& out = output.value();
    const auto& display = controller.value();
    if (!out.contains("CRTC_ID") || !display.contains("MODE_ID") || !display.contains("ACTIVE"))
        return Activation::failure({ErrorInfo::unsupported("missing atomic KMS mode properties"), Wait::None});
    if (out.at("CRTC_ID").value || display.at("MODE_ID").value || display.at("ACTIVE").value)
        return Activation::failure({ErrorInfo::wouldBlock("KMS route changed before activation"), Wait::Controller});
    return Activation::success({port.connectorId, mode, out.at("CRTC_ID").id,
        display.at("MODE_ID").id, display.at("ACTIVE").id});
}
} // namespace

DrmScanoutPlanner::Plan DrmScanoutPlanner::plan(int fd, const DrmConnectorSnapshot& port,
    int width, int height, unsigned format, std::span<const DrmPlanePlacement> reserved)
{
    if (port.connection != DRM_MODE_CONNECTED)
        return Plan::failure({ErrorInfo::hardwareUnavailable("unknown HDMI connection state"), Wait::None});
    if (fd < 0 || !format || width <= 0 || width > UINT16_MAX || height <= 0 || height > UINT16_MAX)
        return Plan::failure({ErrorInfo::invalidArgument("invalid KMS source surface"), Wait::None});
    if (port.cloned)
        return Plan::failure({ErrorInfo::unsupported("HDMI controller is cloned"), Wait::Controller});

    const drmModeModeInfo* mode = nullptr;
    if (port.activeCrtcId) {
        if (!port.active)
            return Plan::failure({ErrorInfo::hardwareUnavailable("assigned HDMI controller is inactive"),
                Wait::Inactive});
        mode = &*port.active;
    } else {
        // Never infer a sink timing from the media or take over a disabled desktop.
        for (const auto& candidate : port.modes) {
            if (!(candidate.type & DRM_MODE_TYPE_PREFERRED)) continue;
            if (mode)
                return Plan::failure({ErrorInfo::unsupported("ambiguous preferred HDMI timing"), Wait::Inactive});
            mode = &candidate;
        }
        if (!mode || !mode->clock || !mode->htotal || !mode->vtotal)
            return Plan::failure({ErrorInfo::hardwareUnavailable("no preferred HDMI timing"), Wait::Inactive});
        if (mode->flags & (DRM_MODE_FLAG_INTERLACE | DRM_MODE_FLAG_DBLSCAN | DRM_MODE_FLAG_3D_MASK))
            return Plan::failure({ErrorInfo::unsupported("preferred HDMI timing is not progressive 2D"),
                Wait::Inactive});
    }
    if (!mode->hdisplay || !mode->vdisplay ||
        int64_t(width) * mode->vdisplay != int64_t(height) * mode->hdisplay)
        return Plan::failure({ErrorInfo::unsupported("presentation needs a planned aspect conversion"), Wait::Inactive});

    std::optional<std::uint64_t> occupiedTop;
    if (port.activeCrtcId) {
        for (const auto& route : port.routes) {
            if (route.crtcId != port.activeCrtcId || route.boundCrtcId != port.activeCrtcId) continue;
            if (!route.zPosition)
                return Plan::failure({ErrorInfo::unsupported("active KMS plane has unknown stacking order"), Wait::None});
            if (!occupiedTop || *route.zPosition > *occupiedTop) occupiedTop = route.zPosition;
        }
    }
    bool freeController = false;
    const auto candidate = std::find_if(port.routes.begin(), port.routes.end(), [&](const auto& route) {
        if (port.activeCrtcId ? route.crtcId != port.activeCrtcId : !route.idleCrtc) return false;
        if (std::any_of(reserved.begin(), reserved.end(), [&](const auto& other) {
                return other.crtc == route.crtcId;
            })) return false;
        freeController = true;
        if (!port.activeCrtcId && route.planeType != DRM_PLANE_TYPE_PRIMARY) return false;
        return !route.boundCrtcId &&
            (!occupiedTop || (route.zPosition && *route.zPosition > *occupiedTop)) &&
            std::find(route.formats.begin(), route.formats.end(), format) != route.formats.end() &&
            std::none_of(reserved.begin(), reserved.end(), [&](const auto& other) {
                return other.plane == route.planeId;
            });
    });
    if (!freeController)
        return Plan::failure({ErrorInfo::wouldBlock("no independent HDMI controller"), Wait::Controller});
    if (candidate == port.routes.end())
        return Plan::failure({ErrorInfo::hardwareUnavailable("no visible unbound KMS plane"), Wait::Plane});

    auto plane = readDrmProperties(fd, candidate->planeId, DRM_MODE_OBJECT_PLANE);
    if (!plane) return Plan::failure({plane.error(), Wait::None});
    const auto& props = plane.value();
    if (!props.contains("FB_ID") || !props.contains("CRTC_ID"))
        return Plan::failure({ErrorInfo::unsupported("missing atomic plane routing properties"), Wait::None});
    if (props.at("FB_ID").value || props.at("CRTC_ID").value)
        return Plan::failure({ErrorInfo::wouldBlock("KMS plane became busy"), Wait::Plane});
    DrmPlanePlacement result{candidate->crtcId, candidate->planeId, static_cast<unsigned>(width),
        static_cast<unsigned>(height), format, props.at("FB_ID").id, props.at("CRTC_ID").id, {}, std::nullopt};
    // KMS represents the source rectangle in 16.16 and the destination in pixels.
    const std::pair<const char*, std::uint64_t> fields[] = {
        {"SRC_X", 0}, {"SRC_Y", 0}, {"SRC_W", uint64_t(width) << 16}, {"SRC_H", uint64_t(height) << 16},
        {"CRTC_X", 0}, {"CRTC_Y", 0}, {"CRTC_W", mode->hdisplay}, {"CRTC_H", mode->vdisplay}};
    static_assert(std::size(fields) == std::tuple_size_v<decltype(result.geometry)>);
    for (std::size_t i = 0; i < result.geometry.size(); ++i) {
        const auto& [name, value] = fields[i];
        auto field = props.find(name);
        if (field == props.end())
            return Plan::failure({ErrorInfo::unsupported("missing plane property " + std::string(name)), Wait::None});
        result.geometry[i] = {field->second.id, value};
    }
    if (!port.activeCrtcId) {
        auto activation = planActivation(fd, port, candidate->crtcId, *mode);
        if (!activation) return Plan::failure(activation.error());
        result.activation = activation.value();
    }
    return Plan::success(result);
}
} // namespace media::display
