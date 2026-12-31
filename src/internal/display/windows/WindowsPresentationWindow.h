#pragma once

#include "internal/display/windows/WindowsConnectorSnapshot.h"
#include "media_transcode/Result.h"

#include <windows.h>
#include <atomic>
#include <future>
#include <memory>
#include <thread>

namespace media::display {

class WindowsPresentationWindow final {
public:
    static Result<std::unique_ptr<WindowsPresentationWindow>> open(const WindowsDesktopMode& mode);
    ~WindowsPresentationWindow();
    HWND handle() const noexcept { return m_window; }
    bool invalidated() const noexcept { return m_changed.load(); }
    Status reveal();

private:
    WindowsPresentationWindow() = default;
    static LRESULT CALLBACK dispatch(HWND, UINT, WPARAM, LPARAM);
    void run(WindowsDesktopMode mode, std::promise<Status> ready);

    HANDLE m_stop{};
    HWND m_window{};
    std::atomic_bool m_changed{};
    std::thread m_thread;
};

} // namespace media::display
