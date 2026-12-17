#pragma once

#include "SectionPage.g.h"

namespace winrt::AcSrvApp::implementation
{
    // Placeholder workspace page: shows the section title and a "coming soon" note.
    struct SectionPage : SectionPageT<SectionPage>
    {
        SectionPage();

        void OnNavigatedTo(Microsoft::UI::Xaml::Navigation::NavigationEventArgs const& e);
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct SectionPage : SectionPageT<SectionPage, implementation::SectionPage>
    {
    };
}
