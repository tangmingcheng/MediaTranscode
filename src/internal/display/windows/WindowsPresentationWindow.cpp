#include "internal/display/windows/WindowsPresentationWindow.h"

#include <limits>
#include <utility>

namespace media::display {
namespace {
constexpr UINT revealWindow = WM_APP + 1;
using Window = Result<std::unique_ptr<WindowsPresentationWindow>>;
}

Window WindowsPresentationWindow::open(const WindowsDesktopMode& mode)
{
    if (mode.cloned)
        return Window::failure(ErrorInfo::unsupported("HDMI desktop is shared with another target"));
    if (!mode.desktopWidth || !mode.desktopHeight ||
        mode.desktopWidth > std::numeric_limits<int>::max() ||
        mode.desktopHeight > std::numeric_limits<int>::max())
        return Window::failure(ErrorInfo::invalidArgument("Invalid HDMI desktop dimensions"));
    auto owner = std::unique_ptr<WindowsPresentationWindow>(new WindowsPresentationWindow);
    owner->m_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!owner->m_stop)
        return Window::failure(ErrorInfo::ioFailure("CreateEventW HDMI window", GetLastError()));
    std::promise<Status> ready;
    auto result = ready.get_future();
    try {
        owner->m_thread = std::thread(&WindowsPresentationWindow::run, owner.get(), mode, std::move(ready));
    } catch (const std::system_error& error) {
        return Window::failure(ErrorInfo::ioFailure("HDMI window thread", error.code().value()));
    }
    auto status = result.get();
    if (!status) return Window::failure(status.error());
    return Window::success(std::move(owner));
}

WindowsPresentationWindow::~WindowsPresentationWindow()
{
    if (m_thread.joinable()) {
        SetEvent(m_stop);
        m_thread.join();
    }
    if (m_stop) CloseHandle(m_stop);
}

Status WindowsPresentationWindow::reveal()
{
    if (!PostMessageW(m_window, revealWindow, 0, 0))
        return Status::failure(ErrorInfo::ioFailure("PostMessageW HDMI reveal", GetLastError()));
    return Status::success();
}

LRESULT CALLBACK WindowsPresentationWindow::dispatch(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_NCCREATE) {
        auto* creation = reinterpret_cast<CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
    }
    auto* self = reinterpret_cast<WindowsPresentationWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_CLOSE) return 0;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (self && (message == WM_DISPLAYCHANGE || message == WM_DPICHANGED)) {
        self->m_changed = true;
        ShowWindow(window, SW_HIDE);
        return 0;
    }
    if (self && message == revealWindow) {
        if (!self->invalidated()) ShowWindow(window, SW_SHOWNOACTIVATE);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

void WindowsPresentationWindow::run(WindowsDesktopMode mode, std::promise<Status> ready)
{
    if (!SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
        ready.set_value(Status::failure(ErrorInfo::ioFailure("HDMI desktop DPI context", GetLastError())));
        return;
    }
    const auto name = L"MediaTranscode.HDMI." + std::to_wstring(GetCurrentThreadId());
    WNDCLASSW type{};
    type.lpfnWndProc = dispatch;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = name.c_str();
    if (!RegisterClassW(&type)) {
        ready.set_value(Status::failure(ErrorInfo::ioFailure("RegisterClassW HDMI", GetLastError())));
        return;
    }
    m_window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
        name.c_str(), L"MediaTranscode HDMI", WS_POPUP, mode.desktopX, mode.desktopY,
        static_cast<int>(mode.desktopWidth), static_cast<int>(mode.desktopHeight),
        nullptr, nullptr, type.hInstance, this);
    if (!m_window) {
        ready.set_value(Status::failure(ErrorInfo::ioFailure("CreateWindowExW HDMI", GetLastError())));
    } else {
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        const auto monitor = MonitorFromWindow(m_window, MONITOR_DEFAULTTONULL);
        if (!monitor || !GetMonitorInfoW(monitor, &info) || mode.sourceName != info.szDevice ||
            info.rcMonitor.left != mode.desktopX || info.rcMonitor.top != mode.desktopY ||
            info.rcMonitor.right - info.rcMonitor.left != static_cast<int>(mode.desktopWidth) ||
            info.rcMonitor.bottom - info.rcMonitor.top != static_cast<int>(mode.desktopHeight)) {
            ready.set_value(Status::failure(ErrorInfo::hardwareUnavailable("HDMI desktop topology changed")));
        } else {
            ready.set_value(Status::success());
            // Service DXGI messages even while the DAG is waiting for input.
            while (MsgWaitForMultipleObjectsEx(1, &m_stop, INFINITE, QS_ALLINPUT,
                                               MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0 + 1) {
                MSG message{};
                if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
                    DispatchMessageW(&message);
            }
            m_changed = true;
        }
        DestroyWindow(m_window);
    }
    UnregisterClassW(name.c_str(), type.hInstance);
}

} // namespace media::display
