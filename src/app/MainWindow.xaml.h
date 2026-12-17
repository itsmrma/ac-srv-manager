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
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
