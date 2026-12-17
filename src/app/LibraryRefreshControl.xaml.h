#pragma once

#include "LibraryRefreshControl.g.h"

namespace winrt::AcSrvApp::implementation
{
    struct LibraryRefreshControl : LibraryRefreshControlT<LibraryRefreshControl>
    {
        LibraryRefreshControl();
        ~LibraryRefreshControl();

        void OnRefreshButtonClick(Microsoft::UI::Xaml::Controls::SplitButton const&,
                                  Microsoft::UI::Xaml::Controls::SplitButtonClickEventArgs const&);
        void OnRefreshItemClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnFullRescanItemClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

    private:
        void UpdateStatus();

        winrt::event_token m_changedToken{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct LibraryRefreshControl : LibraryRefreshControlT<LibraryRefreshControl, implementation::LibraryRefreshControl>
    {
    };
}
