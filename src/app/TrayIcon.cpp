#include "pch.h"
#include "TrayIcon.h"

#include <shellapi.h>
#include <windowsx.h>

#include <cstdint>

namespace AcSrvApp
{
    namespace
    {
        constexpr UINT kCallbackMessage = WM_APP + 1;
        constexpr UINT kIconId = 1;
        constexpr wchar_t kWindowClass[] = L"AcSrvManagerTrayWindow";

        enum MenuId : UINT
        {
            MenuStatus = 1,
            MenuOpen,
            MenuStopAll,
            MenuExit,
        };

        // A round badge with the running server count: green while servers run, grey otherwise.
        HICON MakeCountIcon(std::size_t count)
        {
            constexpr int size = 32;
            BITMAPV5HEADER header{};
            header.bV5Size = sizeof(header);
            header.bV5Width = size;
            header.bV5Height = -size; // top-down
            header.bV5Planes = 1;
            header.bV5BitCount = 32;
            header.bV5Compression = BI_BITFIELDS;
            header.bV5RedMask = 0x00FF0000;
            header.bV5GreenMask = 0x0000FF00;
            header.bV5BlueMask = 0x000000FF;
            header.bV5AlphaMask = 0xFF000000;

            HDC screen = GetDC(nullptr);
            void* bits = nullptr;
            HBITMAP color = CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&header), DIB_RGB_COLORS, &bits, nullptr, 0);
            HDC dc = CreateCompatibleDC(screen);
            ReleaseDC(nullptr, screen);
            if (!color || !dc)
            {
                if (color) DeleteObject(color);
                if (dc) DeleteDC(dc);
                return static_cast<HICON>(LoadImageW(nullptr, IDI_APPLICATION, IMAGE_ICON, 0, 0, LR_SHARED | LR_DEFAULTSIZE));
            }
            auto const previousBitmap = SelectObject(dc, color);

            auto* pixels = static_cast<std::uint32_t*>(bits);
            std::uint32_t const fill = count > 0 ? 0x0F7B0Fu : 0x5C5C5Cu;
            auto inside = [](int x, int y) {
                double const dx = x + 0.5 - size / 2.0;
                double const dy = y + 0.5 - size / 2.0;
                return dx * dx + dy * dy <= (size / 2.0 - 0.5) * (size / 2.0 - 0.5);
            };
            for (int y = 0; y < size; ++y)
            {
                for (int x = 0; x < size; ++x)
                {
                    pixels[y * size + x] = inside(x, y) ? fill : 0u;
                }
            }

            std::wstring const text = count > 99 ? L"99+" : std::to_wstring(count);
            int const height = text.size() == 1 ? 22 : text.size() == 2 ? 18 : 12;
            HFONT font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            auto const previousFont = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            RECT bounds{0, 0, size, size};
            DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            GdiFlush();
            SelectObject(dc, previousFont);
            DeleteObject(font);

            // GDI text leaves alpha at zero: the badge is opaque, the corners transparent.
            for (int y = 0; y < size; ++y)
            {
                for (int x = 0; x < size; ++x)
                {
                    auto& pixel = pixels[y * size + x];
                    pixel = inside(x, y) ? (pixel | 0xFF000000u) : 0u;
                }
            }
            SelectObject(dc, previousBitmap);
            DeleteDC(dc);

            HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
            ICONINFO info{TRUE, 0, 0, mask, color};
            HICON icon = CreateIconIndirect(&info);
            DeleteObject(mask);
            DeleteObject(color);
            return icon;
        }
    }

    TrayIcon::TrayIcon(Labels labels, std::function<void(Command)> handler) : m_labels{std::move(labels)}, m_handler{std::move(handler)}
    {
        auto const instance = GetModuleHandleW(nullptr);
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = &TrayIcon::WindowProc;
        windowClass.hInstance = instance;
        windowClass.lpszClassName = kWindowClass;
        RegisterClassExW(&windowClass); // fails harmlessly when already registered

        m_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        m_window = CreateWindowExW(0, kWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    }

    TrayIcon::~TrayIcon()
    {
        Update(false, 0, {});
        if (m_window)
        {
            DestroyWindow(m_window);
        }
        if (m_icon)
        {
            DestroyIcon(m_icon);
        }
    }

    void TrayIcon::Update(bool visible, std::size_t runningCount, std::wstring const& status)
    {
        m_status = status;
        if (runningCount != m_count)
        {
            m_count = runningCount;
            ReplaceIcon();
        }
        m_visible = visible;
        if (!m_window)
        {
            return;
        }
        if (visible)
        {
            Apply(!m_added);
        }
        else if (m_added)
        {
            NOTIFYICONDATAW data{};
            data.cbSize = sizeof(data);
            data.hWnd = m_window;
            data.uID = kIconId;
            Shell_NotifyIconW(NIM_DELETE, &data);
            m_added = false;
        }
    }

    void TrayIcon::ReplaceIcon()
    {
        auto const previous = m_icon;
        m_icon = MakeCountIcon(m_count);
        if (previous && previous != m_icon)
        {
            DestroyIcon(previous);
        }
    }

    void TrayIcon::Apply(bool add)
    {
        NOTIFYICONDATAW data{};
        data.cbSize = sizeof(data);
        data.hWnd = m_window;
        data.uID = kIconId;
        data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
        data.uCallbackMessage = kCallbackMessage;
        data.hIcon = m_icon;
        wcsncpy_s(data.szTip, m_status.c_str(), _TRUNCATE);
        if (add)
        {
            m_added = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
            data.uVersion = NOTIFYICON_VERSION_4;
            Shell_NotifyIconW(NIM_SETVERSION, &data);
        }
        else
        {
            Shell_NotifyIconW(NIM_MODIFY, &data);
        }
    }

    void TrayIcon::ShowMenu(POINT point)
    {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING | MF_GRAYED, MenuStatus, m_status.c_str());
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, MenuOpen, m_labels.open.c_str());
        AppendMenuW(menu, MF_STRING | (m_count > 0 ? 0 : MF_GRAYED), MenuStopAll, m_labels.stopAll.c_str());
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, MenuExit, m_labels.exit.c_str());
        SetMenuDefaultItem(menu, MenuOpen, FALSE);

        // The menu closes when the user clicks elsewhere only if its window is in the foreground.
        SetForegroundWindow(m_window);
        auto const chosen = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, point.x, point.y, m_window, nullptr);
        PostMessageW(m_window, WM_NULL, 0, 0);
        DestroyMenu(menu);

        switch (chosen)
        {
        case MenuOpen: m_handler(Command::Open); break;
        case MenuStopAll: m_handler(Command::StopAll); break;
        case MenuExit: m_handler(Command::Exit); break;
        default: break;
        }
    }

    LRESULT CALLBACK TrayIcon::WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
        {
            auto const create = reinterpret_cast<CREATESTRUCTW const*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        if (auto* self = reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)))
        {
            return self->HandleMessage(hwnd, message, wParam, lParam);
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    LRESULT TrayIcon::HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == kCallbackMessage)
        {
            switch (LOWORD(lParam))
            {
            case NIN_SELECT:
            case NIN_KEYSELECT:
                m_handler(Command::Open);
                break;
            case WM_CONTEXTMENU:
                ShowMenu({GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam)});
                break;
            default:
                break;
            }
            return 0;
        }
        if (message == m_taskbarCreated && m_taskbarCreated != 0)
        {
            // Explorer restarted: the icon must be added again.
            m_added = false;
            if (m_visible)
            {
                Apply(true);
            }
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}
