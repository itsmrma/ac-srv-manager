// MainWindow: Mod Library integration (Game Root setup wizard, title-bar Library Refresh).
#include "pch.h"
#include "MainWindow.xaml.h"

#include "GameRootSetupPage.xaml.h"
#include "LibraryService.h"

#include <winrt/Microsoft.UI.Input.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::AcSrvApp::implementation
{
    void MainWindow::InitializeLibrary()
    {
        auto& service = ::AcSrvApp::LibraryService::Current();
        service.Initialize(DispatcherQueue());
        m_libraryChangedToken = service.Changed([this] { UpdateGameRootSetup(); });
        Closed([this](auto&&, auto&&) { ::AcSrvApp::LibraryService::Current().Changed(m_libraryChangedToken); });

        // Interactive title-bar content must not be part of the caption drag region.
        AppTitleBar().SizeChanged([this](auto&&, auto&&) { UpdateTitleBarPassthrough(); });
        LibraryRefresh().SizeChanged([this](auto&&, auto&&) { UpdateTitleBarPassthrough(); });

        UpdateGameRootSetup();
    }

    // Shows the first-run wizard instead of the workspace while no valid Game Root is saved.
    void MainWindow::UpdateGameRootSetup()
    {
        const bool required = ::AcSrvApp::LibraryService::Current().SetupRequired();
        if (required == m_inGameRootSetup) return;
        m_inGameRootSetup = required;
        if (required)
        {
            SetupFrame().Navigate(xaml_typename<AcSrvApp::GameRootSetupPage>());
        }
        else
        {
            SetupFrame().Content(nullptr);
        }
        SetupFrame().Visibility(required ? Visibility::Visible : Visibility::Collapsed);
        NavView().Visibility(required ? Visibility::Collapsed : Visibility::Visible);
    }

    void MainWindow::UpdateTitleBarPassthrough()
    {
        if (!AppTitleBar().XamlRoot()) return;
        const auto scale = AppTitleBar().XamlRoot().RasterizationScale();

        // Keep the control clear of the system caption buttons.
        const auto rightInset = AppWindow().TitleBar().RightInset() / scale;
        LibraryRefresh().Margin(ThicknessHelper::FromLengths(0, 0, rightInset + 8, 0));

        const auto bounds = LibraryRefresh().TransformToVisual(nullptr).TransformBounds(
            Windows::Foundation::Rect{0, 0, static_cast<float>(LibraryRefresh().ActualWidth()),
                                      static_cast<float>(LibraryRefresh().ActualHeight())});
        const Windows::Graphics::RectInt32 rect{static_cast<int32_t>(bounds.X * scale), static_cast<int32_t>(bounds.Y * scale),
                                                static_cast<int32_t>(bounds.Width * scale),
                                                static_cast<int32_t>(bounds.Height * scale)};
        Microsoft::UI::Input::InputNonClientPointerSource::GetForWindowId(AppWindow().Id())
            .SetRegionRects(Microsoft::UI::Input::NonClientRegionKind::Passthrough, {rect});
    }
}
