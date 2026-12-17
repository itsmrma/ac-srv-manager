#include "pch.h"
#include "GameRootSettingsPanel.xaml.h"
#if __has_include("GameRootSettingsPanel.g.cpp")
#include "GameRootSettingsPanel.g.cpp"
#endif

#include "LibraryService.h"
#include "LibraryUi.h"
#include "Strings.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
namespace library = ac_srv::core::library;

namespace winrt::AcSrvApp::implementation
{
    GameRootSettingsPanel::GameRootSettingsPanel()
    {
        InitializeComponent();

        using ::AcSrvApp::Strings::Get;
        HeaderText().Text(Get(std::wstring_view{L"Settings_GameRootHeader"}));
        DescriptionText().Text(Get(std::wstring_view{L"Settings_GameRootDescription"}));
        ChangeButton().Content(box_value(Get(std::wstring_view{L"Settings_GameRootChange"})));
        DetectButton().Content(box_value(Get(std::wstring_view{L"Settings_GameRootDetect"})));

        m_changedToken = ::AcSrvApp::LibraryService::Current().Changed([this] { Update(); });
        Update();
    }

    GameRootSettingsPanel::~GameRootSettingsPanel()
    {
        ::AcSrvApp::LibraryService::Current().Changed(m_changedToken);
    }

    void GameRootSettingsPanel::Update()
    {
        using ::AcSrvApp::LibraryUi::Format;
        using ::AcSrvApp::Strings::Get;
        auto& service = ::AcSrvApp::LibraryService::Current();
        const auto root = service.GameRoot();
        PathBox().Text(root ? hstring{root->wstring()} : hstring{});

        if (!m_error.empty())
        {
            StatusBar().Severity(InfoBarSeverity::Error);
            StatusBar().Title(Get(std::wstring_view{L"GameRoot_InvalidTitle"}));
            StatusBar().Message(m_error);
            StatusBar().IsOpen(true);
        }
        else if (root)
        {
            const auto inspection = library::inspect_game_root(*root);
            StatusBar().Severity(inspection.is_valid() ? InfoBarSeverity::Success : InfoBarSeverity::Warning);
            StatusBar().Title(Get(std::wstring_view{inspection.is_valid() ? L"GameRoot_ValidTitle" : L"GameRoot_InvalidTitle"}));
            StatusBar().Message(::AcSrvApp::LibraryUi::DescribeValidity(inspection));
            StatusBar().IsOpen(true);
        }
        else
        {
            StatusBar().IsOpen(false);
        }

        const auto status = service.CurrentStatus();
        LibraryText().Text(Format(L"Library_Summary", {std::to_wstring(status.cars), std::to_wstring(status.tracks),
                                                       std::to_wstring(status.weather)}));
        DiagnosticsText().Text(status.diagnostics > 0 ? Format(L"Library_Diagnostics", {std::to_wstring(status.diagnostics)}) : hstring{});
    }

    void GameRootSettingsPanel::TrySelect(std::filesystem::path const& folder)
    {
        const auto inspection = library::inspect_game_root(folder);
        if (!inspection.is_valid())
        {
            m_error = hstring{folder.wstring()} + L": " + ::AcSrvApp::LibraryUi::DescribeValidity(inspection);
            Update();
            return;
        }
        m_error = {};
        try
        {
            ::AcSrvApp::LibraryService::Current().SelectGameRoot(folder);
        }
        catch (std::exception const& e)
        {
            m_error = ::AcSrvApp::LibraryUi::Format(L"Settings_GameRootSaveFailed", {std::wstring{to_hstring(e.what())}});
        }
        Update();
    }

    void GameRootSettingsPanel::OnChangeClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (const auto folder = ::AcSrvApp::LibraryUi::PickFolder(XamlRoot(), ::AcSrvApp::LibraryService::Current().GameRoot()))
        {
            TrySelect(*folder);
        }
    }

    void GameRootSettingsPanel::OnDetectFlyoutOpening(IInspectable const&, IInspectable const&)
    {
        DetectFlyout().Items().Clear();
        const auto found = ::AcSrvApp::LibraryService::Current().DetectGameRoots();
        if (found.empty())
        {
            MenuFlyoutItem none;
            none.Text(::AcSrvApp::Strings::Get(std::wstring_view{L"Settings_GameRootNoneDetected"}));
            none.IsEnabled(false);
            DetectFlyout().Items().Append(none);
            return;
        }
        for (auto const& inspection : found)
        {
            MenuFlyoutItem item;
            item.Text(hstring{inspection.path.wstring()} + L"  (" + ::AcSrvApp::LibraryUi::DescribeContents(inspection) + L")");
            item.IsEnabled(inspection.is_valid());
            item.Click([this, path = inspection.path](auto&&, auto&&) { TrySelect(path); });
            DetectFlyout().Items().Append(item);
        }
    }
}
