#include "pch.h"
#include "SettingsPage.xaml.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif

#include "ServerRuntimeService.h"
#include "Strings.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>

#include <ac_srv/core/product.hpp>

namespace winrt::AcSrvApp::implementation
{
    SettingsPage::SettingsPage()
    {
        InitializeComponent();

        using ::AcSrvApp::Strings::Get;
        using ac_srv::core::CloseAction;
        CloseActionBox().Header(box_value(Get(std::wstring_view{L"Settings_CloseAction"})));
        Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(CloseActionBox(), Get(std::wstring_view{L"Settings_CloseAction"}));
        CloseActionHint().Text(Get(std::wstring_view{L"Settings_CloseActionHint"}));
        for (auto const key : {L"Settings_CloseAsk", L"Settings_CloseMinimize", L"Settings_CloseStop"})
        {
            CloseActionBox().Items().Append(box_value(Get(std::wstring_view{key})));
        }
        // Items follow the CloseAction order: Ask, MinimizeToTray, StopServersAndExit.
        CloseActionBox().SelectedIndex(static_cast<int32_t>(::AcSrvApp::ServerRuntimeService::Current().CloseAction()));
        CloseActionBox().SelectionChanged([this](auto&&, auto&&) {
            auto const index = CloseActionBox().SelectedIndex();
            if (index >= 0)
            {
                ::AcSrvApp::ServerRuntimeService::Current().SetCloseAction(static_cast<CloseAction>(index));
            }
        });
    }

    void SettingsPage::OnNavigatedTo(Microsoft::UI::Xaml::Navigation::NavigationEventArgs const& e)
    {
        using ::AcSrvApp::Strings::Format;
        using ::AcSrvApp::Strings::Get;

        HeaderText().Text(Get(std::wstring_view{L"Settings_Title"}));
        ThemeText().Text(Get(std::wstring_view{L"Settings_Theme"}));
        BackdropText().Text(Format(L"Settings_Backdrop", unbox_value_or<hstring>(e.Parameter(), hstring{})));
        VersionText().Text(Format(L"About_Version", to_hstring(ac_srv::core::product_info().version)));
    }
}
