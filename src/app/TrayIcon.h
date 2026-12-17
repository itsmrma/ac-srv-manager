#pragma once

#include <functional>
#include <string>

namespace AcSrvApp
{
    // Win32 System Tray icon (Shell_NotifyIconW) showing the number of running Server Instances,
    // with a context menu: the running count, Open Window, Stop All Servers and Exit. Create and
    // use it on the UI thread; its hidden message window is served by the UI thread's message loop.
    class TrayIcon
    {
    public:
        enum class Command
        {
            Open,
            StopAll,
            Exit,
        };

        struct Labels
        {
            std::wstring open;
            std::wstring stopAll;
            std::wstring exit;
        };

        TrayIcon(Labels labels, std::function<void(Command)> handler);
        ~TrayIcon();
        TrayIcon(TrayIcon const&) = delete;
        TrayIcon& operator=(TrayIcon const&) = delete;

        // Shows or hides the icon. `status` is the tooltip and the first (disabled) menu line.
        void Update(bool visible, std::size_t runningCount, std::wstring const& status);

    private:
        static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
        LRESULT HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
        void Apply(bool add);
        void ShowMenu(POINT point);
        void ReplaceIcon();

        Labels m_labels;
        std::function<void(Command)> m_handler;
        HWND m_window = nullptr;
        HICON m_icon = nullptr;
        UINT m_taskbarCreated = 0;
        bool m_visible = false;
        bool m_added = false;
        std::size_t m_count = static_cast<std::size_t>(-1);
        std::wstring m_status;
    };
}
