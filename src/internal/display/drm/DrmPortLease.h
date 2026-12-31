#pragma once

#include "DrmConnectorSnapshot.h"
#include "media_transcode/Result.h"

#include <memory>
#include <string_view>

namespace media::display {

// This lease belongs to the configured output, not to the current monitor.
// Keep it across hotplug and independent of the DRM master file description.
class DrmPortLease final {
public:
    static Result<std::unique_ptr<DrmPortLease>> acquire(std::string_view portId);
    ~DrmPortLease();
    DrmPortLease(const DrmPortLease&) = delete;
    DrmPortLease& operator=(const DrmPortLease&) = delete;

    // Poll only the leased connector. Route planning still needs a full snapshot.
    Result<drmModeConnection> connection();
    Result<DrmConnectorSnapshot> snapshot();
    Status probeModes(int masterFd, unsigned connector);
    const std::string& portId() const noexcept { return m_port; }

private:
    explicit DrmPortLease(std::string port) : m_port(std::move(port)) {}
    std::string m_port;
    int m_directory = -1;
    bool m_probePending = true;
};
} // namespace media::display
