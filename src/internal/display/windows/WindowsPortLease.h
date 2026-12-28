#pragma once

#include "internal/display/windows/WindowsConnectorSnapshot.h"
#include "media_transcode/Result.h"

#include <memory>

namespace media::display {

class WindowsPortLease final {
public:
    static Result<std::unique_ptr<WindowsPortLease>> acquire(const std::string& port);
    Result<std::optional<WindowsConnectorSnapshot>> snapshot() const;
    ~WindowsPortLease();
    WindowsPortLease(const WindowsPortLease&) = delete;
    WindowsPortLease& operator=(const WindowsPortLease&) = delete;

private:
    explicit WindowsPortLease(const std::string& port) : m_port(port) {}
    std::string m_port;
    void* m_handle{};
};

} // namespace media::display
