#pragma once

#include "MainWindow.g.h"
#include "TrayIcon.h"

#include <memory>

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

        // Server Instances: title-bar Start/Stop/Restart, System Tray and close confirmation
        // (MainWindow.Runtime.cpp).
        void InitializeRuntime();
        void UpdateServerControls();
        void UpdateTray();
        void ShowFromTray();
        void HideToTray();
        fire_and_forget OnServerStartStop();
        fire_and_forget OnServerRestart();
        fire_and_forget OnCloseRequested();
        fire_and_forget OnTrayCommand(::AcSrvApp::TrayIcon::Command command);
        void ExitApplication();
        std::unique_ptr<::AcSrvApp::TrayIcon> m_tray;
        winrt::event_token m_runtimeToken{};
        std::int64_t m_runtimeSubscription{};
        bool m_hiddenToTray = false;
        bool m_exiting = false;
        bool m_closePromptOpen = false;
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
