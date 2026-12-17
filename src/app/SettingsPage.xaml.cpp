#include "pch.h"
#include "SettingsPage.xaml.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif

#include "Strings.h"

#include <ac_srv/core/product.hpp>

namespace winrt::AcSrvApp::implementation
{
    SettingsPage::SettingsPage()
    {
        InitializeComponent();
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
