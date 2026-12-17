#include "pch.h"
#include "LibraryRefreshControl.xaml.h"
#if __has_include("LibraryRefreshControl.g.cpp")
#include "LibraryRefreshControl.g.cpp"
#endif

#include "LibraryService.h"
#include "LibraryUi.h"
#include "Strings.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ac_srv::core::library::RefreshMode;

namespace winrt::AcSrvApp::implementation
{
    LibraryRefreshControl::LibraryRefreshControl()
    {
        InitializeComponent();

        using ::AcSrvApp::Strings::Get;
        RefreshLabel().Text(Get(std::wstring_view{L"Library_Refresh"}));
        RefreshItem().Text(Get(std::wstring_view{L"Library_Refresh"}));
        FullRescanItem().Text(Get(std::wstring_view{L"Library_FullRescan"}));
        ToolTipService::SetToolTip(FullRescanItem(), box_value(Get(std::wstring_view{L"Library_FullRescanTooltip"})));

        m_changedToken = ::AcSrvApp::LibraryService::Current().Changed([this] { UpdateStatus(); });
        UpdateStatus();
    }

    LibraryRefreshControl::~LibraryRefreshControl()
    {
        ::AcSrvApp::LibraryService::Current().Changed(m_changedToken);
    }

    void LibraryRefreshControl::OnRefreshButtonClick(SplitButton const&, SplitButtonClickEventArgs const&)
    {
        ::AcSrvApp::LibraryService::Current().Refresh(RefreshMode::Incremental);
    }

    void LibraryRefreshControl::OnRefreshItemClick(IInspectable const&, RoutedEventArgs const&)
    {
        ::AcSrvApp::LibraryService::Current().Refresh(RefreshMode::Incremental);
    }

    void LibraryRefreshControl::OnFullRescanItemClick(IInspectable const&, RoutedEventArgs const&)
    {
        ::AcSrvApp::LibraryService::Current().Refresh(RefreshMode::Full);
    }

    void LibraryRefreshControl::UpdateStatus()
    {
        using ::AcSrvApp::LibraryUi::Format;
        using ::AcSrvApp::Strings::Get;
        auto& service = ::AcSrvApp::LibraryService::Current();
        const auto status = service.CurrentStatus();
        const bool hasRoot = service.GameRoot().has_value();

        RefreshButton().IsEnabled(hasRoot);
        BusyRing().IsActive(status.refreshing);
        BusyRing().Visibility(status.refreshing ? Visibility::Visible : Visibility::Collapsed);

        hstring text;
        if (!hasRoot)
        {
            text = Get(std::wstring_view{L"Library_NoGameRoot"});
        }
        else if (status.refreshing)
        {
            text = status.total > 0
                       ? Format(L"Library_ScanningProgress", {std::to_wstring(status.scanned), std::to_wstring(status.total)})
                       : Get(std::wstring_view{L"Library_Scanning"});
        }
        else
        {
            text = Format(L"Library_Status", {std::to_wstring(status.cars), std::to_wstring(status.tracks)});
        }
        StatusText().Text(text);

        hstring tooltip = Get(std::wstring_view{L"Library_RefreshTooltip"});
        if (!status.error.empty())
        {
            tooltip = tooltip + L"\n" + Format(L"Library_RefreshFailed", {to_hstring(status.error)});
        }
        else if (status.last)
        {
            tooltip = tooltip + L"\n" +
                      Format(L"Library_LastRefresh", {std::to_wstring(status.last->added), std::to_wstring(status.last->updated),
                                                      std::to_wstring(status.last->removed)});
        }
        ToolTipService::SetToolTip(RefreshButton(), box_value(tooltip));
    }
}
