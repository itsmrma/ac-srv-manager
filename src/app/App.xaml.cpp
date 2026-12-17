#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::AcSrvApp::implementation
{
    App::App()
    {
        // v1 ships an English-only UI (Strings/en-US). Pin the app language so built-in
        // control strings (e.g. NavigationView "Settings") match instead of following the OS locale.
        Microsoft::Windows::Globalization::ApplicationLanguages::PrimaryLanguageOverride(L"en-US");

#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e) {
            if (IsDebuggerPresent())
            {
                [[maybe_unused]] auto errorMessage = e.Message();
                __debugbreak();
            }
        });
#endif
    }

    void App::OnLaunched([[maybe_unused]] LaunchActivatedEventArgs const& e)
    {
        m_window = make<MainWindow>();
        m_window.Activate();
    }
}
