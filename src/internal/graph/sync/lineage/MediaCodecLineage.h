#pragma once

#include "internal/graph/sync/MediaCanonicalLineage.h"
#include "internal/graph/sync/lineage/MediaVideoDecodeLineage.h"
#include "internal/graph/sync/lineage/MediaVideoDisplayLineage.h"
#include "internal/graph/sync/lineage/MediaVideoEncodeLineage.h"
#include <concepts>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <variant>

namespace media::ffmpeg::graph {

// An ingress observation has no playback or synchronization authority.
// Its generation belongs to the input, not to a synchronized clock group.
struct MediaVideoIngressLineage final {
    std::uint64_t generation;
    std::optional<std::int64_t> receivedAtNs;

    bool valid() const noexcept { return generation && (!receivedAtNs || *receivedAtNs > 0); }
};

using MediaCodecLineage = std::variant<
    std::shared_ptr<const MediaCanonicalLineage>,
    std::shared_ptr<const MediaVideoDecodeLineage>,
    std::shared_ptr<const MediaVideoDisplayLineage>,
    MediaVideoEncodeLineage,
    MediaVideoIngressLineage>;

template<class T>
concept MediaCodecLineageProduct = std::same_as<T, MediaCanonicalLineage> ||
    std::same_as<T, MediaVideoDecodeLineage> ||
    std::same_as<T, MediaVideoDisplayLineage> ||
    std::same_as<T, MediaVideoEncodeLineage> || std::same_as<T, MediaVideoIngressLineage>;

template<MediaCodecLineageProduct T>
using MediaCodecLineageValue = std::conditional_t<
    std::same_as<T, MediaVideoEncodeLineage> || std::same_as<T, MediaVideoIngressLineage>,
    T, std::shared_ptr<const T>>;

::media::Status validateMediaCodecLineage(const MediaCodecLineage& lineage);
std::uint64_t mediaCodecLineageGeneration(const MediaCodecLineage& lineage) noexcept;

template<MediaCodecLineageProduct T>
::media::Result<MediaCodecLineageValue<T>> selectMediaCodecLineage(
    const MediaCodecLineage& lineage)
{
    const auto* selected = std::get_if<MediaCodecLineageValue<T>>(&lineage);
    if (!selected) {
        return ::media::Result<MediaCodecLineageValue<T>>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Codec lineage does not match the consumer's planned product"));
    }
    const bool present = [&] {
        if constexpr (std::same_as<T, MediaVideoIngressLineage>)
            return selected->valid();
        else if constexpr (std::same_as<T, MediaVideoEncodeLineage>)
            return static_cast<bool>(selected->canonical);
        else
            return static_cast<bool>(*selected);
    }();
    if (!present)
        return ::media::Result<MediaCodecLineageValue<T>>::failure(
            ::media::ErrorInfo::invalidArgument("Codec lineage product is empty"));
    return ::media::Result<MediaCodecLineageValue<T>>::success(*selected);
}

} // namespace media::ffmpeg::graph
