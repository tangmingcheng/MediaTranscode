#pragma once

#include "media_transcode/Result.h"

#include <cstdint>
#include <map>
#include <string>

namespace media::display {
struct DrmProperty {
    unsigned id;
    std::uint64_t value;
};

using DrmObjectProperties = std::map<std::string, DrmProperty, std::less<>>;
Result<DrmObjectProperties> readDrmProperties(int fd, unsigned object, unsigned type);
} // namespace media::display
