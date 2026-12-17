#pragma once

#include "MainWindow.g.h"

namespace winrt::AcSrvApp::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();

    private:
        void ConfigureTitleBar();
        void ApplyBackdrop();
        void BuildNavigation();
        void InitializePresets();
        void UpdateTitleBarPassthrough();
        void OnNavSelectionChanged(Microsoft::UI::Xaml::Controls::NavigationView const& sender,
                                   Microsoft::UI::Xaml::Controls::NavigationViewSelectionChangedEventArgs const& args);

        hstring m_backdropName;

        // Mod Library integration (MainWindow.Library.cpp).
        void InitializeLibrary();
        void UpdateGameRootSetup();
        winrt::event_token m_libraryChangedToken{};
        bool m_inGameRootSetup = false;

        // Preflight Check drawer (MainWindow.Preflight.cpp).
        void InitializePreflight();
        void SchedulePreflight();
        void RunPreflightNow();
        void NavigateToSection(std::string_view tag);
        Microsoft::UI::Dispatching::DispatcherQueueTimer m_preflightTimer{nullptr};
        std::int64_t m_preflightSubscription{};
        winrt::event_token m_preflightLibraryToken{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
