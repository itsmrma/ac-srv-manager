// MainWindow: Mod Library integration (Game Root setup wizard, title-bar Library Refresh).
#include "pch.h"
#include "MainWindow.xaml.h"

#include "GameRootSetupPage.xaml.h"
#include "LibraryService.h"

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
        PreflightDrawer().IsPaneOpen(false);
        PreflightDrawer().Visibility(required ? Visibility::Collapsed : Visibility::Visible);
        PreflightButton().Visibility(required ? Visibility::Collapsed : Visibility::Visible);
    }
}
