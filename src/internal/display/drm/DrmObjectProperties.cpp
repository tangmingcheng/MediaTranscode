#include "DrmObjectProperties.h"

#include <cerrno>
#include <memory>
#include <xf86drmMode.h>

namespace media::display {
Result<DrmObjectProperties> readDrmProperties(int fd, unsigned object, unsigned type)
{
    using Properties = Result<DrmObjectProperties>;
    std::unique_ptr<drmModeObjectProperties, decltype(&drmModeFreeObjectProperties)> props(
        drmModeObjectGetProperties(fd, object, type), drmModeFreeObjectProperties);
    if (!props) return Properties::failure(ErrorInfo::ioFailure("drmModeObjectGetProperties", errno));
    DrmObjectProperties values;
    for (unsigned i = 0; i < props->count_props; ++i) {
        std::unique_ptr<drmModePropertyRes, decltype(&drmModeFreeProperty)> prop(
            drmModeGetProperty(fd, props->props[i]), drmModeFreeProperty);
        if (!prop) return Properties::failure(ErrorInfo::ioFailure("drmModeGetProperty", errno));
        const DrmProperty current{prop->prop_id, props->prop_values[i]};
        const auto [it, inserted] = values.emplace(prop->name, current);
        if (!inserted && (it->second.id != current.id || it->second.value != current.value))
            return Properties::failure(ErrorInfo::unsupported(
                "conflicting DRM object property " + std::string(prop->name)));
    }
    return Properties::success(std::move(values));
}
} // namespace media::display
