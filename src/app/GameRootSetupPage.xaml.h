#pragma once

#include "GameRootSetupPage.g.h"

#include <ac_srv/core/library/game_root.hpp>

#include <vector>

namespace winrt::AcSrvApp::implementation
{
    struct GameRootSetupPage : GameRootSetupPageT<GameRootSetupPage>
    {
        GameRootSetupPage();

        void OnDetectedSelectionChanged(Windows::Foundation::IInspectable const&,
                                        Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
        void OnDetectAgainClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnPathTextChanged(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Controls::TextChangedEventArgs const&);
        void OnBrowseClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnContinueClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

    private:
        void Detect();
        void Validate();

        std::vector<ac_srv::core::library::GameRootInspection> m_detected;
        bool m_valid = false;
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct GameRootSetupPage : GameRootSetupPageT<GameRootSetupPage, implementation::GameRootSetupPage>
    {
    };
}
