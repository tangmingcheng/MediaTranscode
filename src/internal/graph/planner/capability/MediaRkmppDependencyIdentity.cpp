#include "internal/graph/planner/capability/MediaRkmppDependencyIdentity.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavutil/avutil.h>
}

namespace media::ffmpeg::graph {

namespace {
bool sameLibraryConfiguration() noexcept
{
    const std::string_view configuration(avutil_configuration());
    return configuration == avcodec_configuration() && configuration == avfilter_configuration();
}
}

bool MediaRkmppDependencyIdentity::matchesNativeAacRetention() noexcept
{
    const std::string_view revision(av_version_info());
    return (revision == "92aec19" || revision == "ab1e61a") && sameLibraryConfiguration();
}

bool MediaRkmppDependencyIdentity::matchesRuntime() noexcept
{
    // This audited revision preserves last_pkt close ownership and adds the
    // MPP picture-associated opaque contract. Deployment also checks MPP hashes.
    return std::string_view(av_version_info()) == "92aec19" && sameLibraryConfiguration();
}

} // namespace media::ffmpeg::graph
