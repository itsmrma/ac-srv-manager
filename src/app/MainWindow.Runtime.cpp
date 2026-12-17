// MainWindow: Server Instance controls in the title bar, the System Tray icon and the close
// confirmation while servers run.
#include "pch.h"
#include "MainWindow.xaml.h"

#include "PresetSession.h"
#include "RuntimeUi.h"
#include "ServerRuntimeService.h"
#include "Strings.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ac_srv::core::CloseAction;
using ::AcSrvApp::ServerRuntimeService;
using ::AcSrvApp::Strings::Format;
using ::AcSrvApp::Strings::Get;

namespace winrt::AcSrvApp::implementation
{
    void MainWindow::InitializeRuntime()
    {
        auto& runtime = ServerRuntimeService::Current();
        runtime.Initialize(DispatcherQueue());

        auto const restart = Get(std::wstring_view{L"Runtime_Restart"});
        ToolTipService::SetToolTip(ServerRestartButton(), box_value(restart));
        Automation::AutomationProperties::SetName(ServerRestartButton(), restart);
        ServerStartButton().Click([this](auto&&, auto&&) { OnServerStartStop(); });
        ServerRestartButton().Click([this](auto&&, auto&&) { OnServerRestart(); });
        ServerControls().SizeChanged([this](auto&&, auto&&) { UpdateTitleBarPassthrough(); });

        m_tray = std::make_unique<::AcSrvApp::TrayIcon>(
            ::AcSrvApp::TrayIcon::Labels{
                std::wstring{Get(std::wstring_view{L"Tray_Open"})},
                std::wstring{Get(std::wstring_view{L"Tray_StopAll"})},
                std::wstring{Get(std::wstring_view{L"Tray_Exit"})},
            },
            [this](::AcSrvApp::TrayIcon::Command command) {
                // Leave the tray's window procedure before acting (Exit destroys the tray window).
                DispatcherQueue().TryEnqueue([this, command] { OnTrayCommand(command); });
            });

        m_runtimeToken = runtime.Changed([this] {
            UpdateServerControls();
            UpdateTray();
            SchedulePreflight(); // running presets change the cross-preset port checks
        });
        m_runtimeSubscription = ::AcSrvApp::PresetSession::Current().Subscribe([this](::AcSrvApp::PresetChange) { UpdateServerControls(); });

        AppWindow().Closing([this](Microsoft::UI::Windowing::AppWindow const&, Microsoft::UI::Windowing::AppWindowClosingEventArgs const& args) {
            if (m_exiting || ServerRuntimeService::Current().RunningCount() == 0)
            {
                return;
            }
            args.Cancel(true);
            OnCloseRequested();
        });
        Closed([this](auto&&, auto&&) {
            ServerRuntimeService::Current().Changed(m_runtimeToken);
            ::AcSrvApp::PresetSession::Current().Unsubscribe(m_runtimeSubscription);
            m_tray.reset();
        });

        UpdateServerControls();
        UpdateTray();
    }

    void MainWindow::UpdateServerControls()
    {
        auto& runtime = ServerRuntimeService::Current();
        auto const& id = ::AcSrvApp::PresetSession::Current().ActiveId();
        auto const state = runtime.State(id);
        auto const running = state.status == ac_srv::core::InstanceStatus::Running;
        auto const busy = runtime.IsBusy(id);

        ServerStatusDot().Fill(::AcSrvApp::RuntimeUi::StatusBrush(id));
        ServerStartText().Text(Get(std::wstring_view{running ? L"Runtime_Stop" : L"Runtime_Start"}));
        ServerStartIcon().Glyph(running ? L"\uE71A" : L"\uE768"); // Stop / Play
        ServerStartButton().IsEnabled(!id.empty() && !busy);
        ServerRestartButton().Visibility(running ? Visibility::Visible : Visibility::Collapsed);
        ServerRestartButton().IsEnabled(!busy);

        std::wstring tip{::AcSrvApp::RuntimeUi::StatusText(id)};
        if (state.status == ac_srv::core::InstanceStatus::Error && !state.error.empty())
        {
            tip += L": " + std::wstring{to_hstring(state.error)};
        }
        ToolTipService::SetToolTip(ServerStartButton(), box_value(hstring{tip}));
        Automation::AutomationProperties::SetName(ServerStartButton(), ServerStartText().Text());
        Automation::AutomationProperties::SetHelpText(ServerStartButton(), hstring{tip});
    }

    void MainWindow::UpdateTray()
    {
        if (!m_tray)
        {
            return;
        }
        auto const count = ServerRuntimeService::Current().RunningCount();
        std::wstring status{Get(std::wstring_view{L"AppDisplayName"})};
        status += L" \u2013 ";
        status += ::AcSrvApp::RuntimeUi::RunningSummary(count);
        m_tray->Update(m_hiddenToTray || count > 0, count, status);
    }

    void MainWindow::HideToTray()
    {
        m_hiddenToTray = true;
        UpdateTray();
        AppWindow().Hide();
    }

    void MainWindow::ShowFromTray()
    {
        m_hiddenToTray = false;
        AppWindow().Show();
        if (auto presenter = AppWindow().Presenter().try_as<Microsoft::UI::Windowing::OverlappedPresenter>();
            presenter && presenter.State() == Microsoft::UI::Windowing::OverlappedPresenterState::Minimized)
        {
            presenter.Restore();
        }
        Activate();
        UpdateTray();
    }

    void MainWindow::ExitApplication()
    {
        m_exiting = true;
        m_tray.reset();
        Close();
    }

    fire_and_forget MainWindow::OnServerStartStop()
    {
        auto lifetime = get_strong();
        auto& runtime = ServerRuntimeService::Current();
        auto const id = ::AcSrvApp::PresetSession::Current().ActiveId();
        if (runtime.IsRunning(id))
        {
            co_await runtime.StopAsync(id);
        }
        else
        {
            co_await runtime.StartAsync(Content().XamlRoot(), id);
        }
    }

    fire_and_forget MainWindow::OnServerRestart()
    {
        auto lifetime = get_strong();
        co_await ServerRuntimeService::Current().RestartAsync(Content().XamlRoot(), ::AcSrvApp::PresetSession::Current().ActiveId());
    }

    fire_and_forget MainWindow::OnCloseRequested()
    {
        auto lifetime = get_strong();
        if (m_closePromptOpen)
        {
            co_return;
        }
        auto& runtime = ServerRuntimeService::Current();
        auto action = runtime.CloseAction();
        if (action == CloseAction::Ask)
        {
            m_closePromptOpen = true;
            StackPanel content;
            content.Spacing(12);
            TextBlock message;
            message.Text(Format(L"Close_Message", ::AcSrvApp::RuntimeUi::RunningSummary(runtime.RunningCount())));
            message.TextWrapping(TextWrapping::WrapWholeWords);
            CheckBox remember;
            remember.Content(box_value(Get(std::wstring_view{L"Close_Remember"})));
            content.Children().Append(message);
            content.Children().Append(remember);

            ContentDialog dialog;
            dialog.XamlRoot(Content().XamlRoot());
            dialog.Title(box_value(Get(std::wstring_view{L"Close_Title"})));
            dialog.Content(content);
            dialog.PrimaryButtonText(Get(std::wstring_view{L"Close_Minimize"}));
            dialog.SecondaryButtonText(Get(std::wstring_view{L"Close_StopAndExit"}));
            dialog.CloseButtonText(Get(std::wstring_view{L"Dialog_Cancel"}));
            dialog.DefaultButton(ContentDialogButton::Primary);
            auto const result = co_await dialog.ShowAsync();
            m_closePromptOpen = false;
            if (result == ContentDialogResult::None)
            {
                co_return;
            }
            action = result == ContentDialogResult::Primary ? CloseAction::MinimizeToTray : CloseAction::StopServersAndExit;
            if (remember.IsChecked().Value())
            {
                runtime.SetCloseAction(action);
            }
        }

        if (action == CloseAction::MinimizeToTray)
        {
            HideToTray();
            co_return;
        }
        co_await runtime.StopAllAsync();
        ExitApplication();
    }

    fire_and_forget MainWindow::OnTrayCommand(::AcSrvApp::TrayIcon::Command command)
    {
        auto lifetime = get_strong();
        switch (command)
        {
        case ::AcSrvApp::TrayIcon::Command::Open:
            ShowFromTray();
            break;
        case ::AcSrvApp::TrayIcon::Command::StopAll:
            co_await ServerRuntimeService::Current().StopAllAsync();
            break;
        case ::AcSrvApp::TrayIcon::Command::Exit:
            // Server Instances never outlive the application.
            co_await ServerRuntimeService::Current().StopAllAsync();
            ExitApplication();
            break;
        }
    }
}
