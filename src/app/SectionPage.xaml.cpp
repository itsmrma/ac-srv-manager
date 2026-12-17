#include "pch.h"
#include "SectionPage.xaml.h"
#if __has_include("SectionPage.g.cpp")
#include "SectionPage.g.cpp"
#endif

#include "Strings.h"

namespace winrt::AcSrvApp::implementation
{
    SectionPage::SectionPage()
    {
        InitializeComponent();
    }

    void SectionPage::OnNavigatedTo(Microsoft::UI::Xaml::Navigation::NavigationEventArgs const& e)
    {
        HeaderText().Text(unbox_value_or<hstring>(e.Parameter(), hstring{}));
        BodyText().Text(::AcSrvApp::Strings::Get(std::wstring_view{L"Placeholder_ComingSoon"}));
    }
}
