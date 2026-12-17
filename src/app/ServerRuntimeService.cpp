#include "pch.h"
#include "ServerRuntimeService.h"

#include "Dialogs.h"
#include "LibraryService.h"
#include "PreflightUi.h"
#include "PresetSession.h"
#include "Strings.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::Strings::Format;
using ::AcSrvApp::Strings::Get;

namespace AcSrvApp
{
    namespace
    {
        UIElement TextWithContent(hstring const& text, UIElement const& content)
        {
            StackPanel panel;
            panel.Spacing(12);
            TextBlock body;
            body.Text(text);
            body.TextWrapping(TextWrapping::WrapWholeWords);
            panel.Children().Append(body);
            panel.Children().Append(content);
            return panel;
        }
    }

    ServerRuntimeService& ServerRuntimeService::Current()
    {
        // Intentionally leaked: the Job Object of each instance ends its acServer with the process.
        static auto* service = new ServerRuntimeService();
        return *service;
    }

    void ServerRuntimeService::Initialize(Microsoft::UI::Dispatching::DispatcherQueue const& dispatcher)
    {
        m_dispatcher = dispatcher;
        m_settingsFile = AppDataFolder() / L"app_settings.json";
        m_settings = ac_srv::core::load_app_settings(m_settingsFile);
        m_runtime = std::make_unique<ac_srv::core::ServerRuntime>(ac_srv::core::make_process_launcher());
        m_runtime->on_change([this](std::string const&) { QueueNotify(); });
    }

    ac_srv::core::InstanceState ServerRuntimeService::State(std::string const& presetId) const
    {
        return m_runtime ? m_runtime->state(presetId) : ac_srv::core::InstanceState{};
    }

    bool ServerRuntimeService::IsRunning(std::string const& presetId) const
    {
        return m_runtime && m_runtime->is_running(presetId);
    }

    bool ServerRuntimeService::IsBusy(std::string const& presetId) const
    {
        return m_busy.contains(presetId);
    }

    std::size_t ServerRuntimeService::RunningCount() const
    {
        return m_runtime ? m_runtime->running_count() : 0;
    }

    std::shared_ptr<ac_srv::core::ConsoleStream> ServerRuntimeService::Console(std::string const& presetId)
    {
        return m_runtime->console(presetId);
    }

    std::optional<ac_srv::core::LiveSnapshot> ServerRuntimeService::Live(std::string const& presetId) const
    {
        return m_runtime ? m_runtime->live(presetId) : std::nullopt;
    }

    bool ServerRuntimeService::BroadcastChat(std::string const& presetId, std::string_view text)
    {
        return m_runtime && m_runtime->broadcast_chat(presetId, text);
    }

    bool ServerRuntimeService::Kick(std::string const& presetId, int carId)
    {
        return m_runtime && m_runtime->kick(presetId, carId);
    }

    bool ServerRuntimeService::NextSession(std::string const& presetId)
    {
        return m_runtime && m_runtime->next_session(presetId);
    }

    bool ServerRuntimeService::RestartSession(std::string const& presetId)
    {
        return m_runtime && m_runtime->restart_session(presetId);
    }

    bool ServerRuntimeService::Ban(std::string const& presetId, int carId)
    {
        return m_runtime && m_runtime->ban(presetId, carId, [&presetId](std::string const& guid) {
            PresetSession::Current().AddToBlacklist(presetId, guid);
        }).has_value();
    }

    void ServerRuntimeService::SetCloseAction(ac_srv::core::CloseAction action)
    {
        m_settings.close_action = action;
        try
        {
            ac_srv::core::save_app_settings(m_settingsFile, m_settings);
        }
        catch (std::exception const&)
        {
            // The choice still applies to this session.
        }
    }

    void ServerRuntimeService::QueueNotify()
    {
        if (m_notifyQueued.exchange(true) || !m_dispatcher)
        {
            return;
        }
        m_dispatcher.TryEnqueue([this] {
            m_notifyQueued = false;
            m_changed();
        });
    }

    void ServerRuntimeService::SetBusy(std::string const& presetId, bool busy)
    {
        if (busy)
        {
            m_busy.insert(presetId);
        }
        else
        {
            m_busy.erase(presetId);
        }
        m_changed();
    }

    Windows::Foundation::IAsyncAction ServerRuntimeService::StartAsync(XamlRoot root, std::string presetId)
    {
        co_await LaunchAsync(root, std::move(presetId), false);
    }

    Windows::Foundation::IAsyncAction ServerRuntimeService::RestartAsync(XamlRoot root, std::string presetId)
    {
        co_await LaunchAsync(root, std::move(presetId), true);
    }

    Windows::Foundation::IAsyncAction ServerRuntimeService::LaunchAsync(XamlRoot root, std::string presetId, bool restart)
    {
        if (!m_runtime || IsBusy(presetId) || (!restart && IsRunning(presetId)))
        {
            co_return;
        }
        auto const gameRoot = LibraryService::Current().GameRoot();
        if (!gameRoot)
        {
            co_await Dialogs::ShowError(root, Get(std::wstring_view{L"Runtime_NoGameRoot"}));
            co_return;
        }

        auto& session = PresetSession::Current();
        ac_srv::core::InstanceLaunch launch;
        ac_srv::core::PreflightReport report;
        hstring problem;
        try
        {
            // The working configuration: what the editor shows, saved or not.
            launch = {presetId, session.WorkingOf(presetId), *gameRoot, session.RuntimeStageDir(presetId)};
            report = PreflightUi::Run(launch.config, presetId, ac_srv::core::PreflightTarget::Launch);
        }
        catch (std::exception const& e)
        {
            problem = to_hstring(e.what());
        }
        if (!problem.empty())
        {
            co_await Dialogs::ShowError(root, problem);
            co_return;
        }

        // Errors block the launch; warnings ask for confirmation.
        if (!report.issues.empty() && root)
        {
            ContentDialog dialog;
            dialog.XamlRoot(root);
            dialog.Title(box_value(Get(std::wstring_view{report.blocking() ? L"Runtime_BlockedTitle" : L"Runtime_WarningsTitle"})));
            dialog.Content(TextWithContent(Get(std::wstring_view{report.blocking() ? L"Runtime_BlockedMessage" : L"Runtime_WarningsMessage"}),
                                           PreflightUi::IssueList(report)));
            if (report.blocking())
            {
                dialog.CloseButtonText(Get(std::wstring_view{L"Dialog_Ok"}));
            }
            else
            {
                dialog.PrimaryButtonText(Get(std::wstring_view{L"Runtime_StartAnyway"}));
                dialog.CloseButtonText(Get(std::wstring_view{L"Dialog_Cancel"}));
                dialog.DefaultButton(ContentDialogButton::Primary);
            }
            if (co_await dialog.ShowAsync() != ContentDialogResult::Primary || report.blocking())
            {
                co_return;
            }
        }
        else if (report.blocking())
        {
            co_return;
        }

        SetBusy(presetId, true);
        apartment_context uiThread;
        co_await resume_background();
        std::string error;
        try
        {
            if (restart)
            {
                m_runtime->restart(launch);
            }
            else
            {
                m_runtime->start(launch);
            }
        }
        catch (std::exception const& e)
        {
            error = e.what();
        }
        co_await uiThread;
        SetBusy(presetId, false);

        if (error.empty())
        {
            if (auto const state = State(presetId); state.status == ac_srv::core::InstanceStatus::Error)
            {
                error = state.error;
            }
        }
        if (!error.empty())
        {
            co_await Dialogs::ShowError(root, Format(L"Runtime_StartFailed", to_hstring(error)));
        }
    }

    Windows::Foundation::IAsyncAction ServerRuntimeService::StopAsync(std::string presetId)
    {
        if (!m_runtime || IsBusy(presetId) || !IsRunning(presetId))
        {
            co_return;
        }
        SetBusy(presetId, true);
        apartment_context uiThread;
        co_await resume_background();
        m_runtime->stop(presetId);
        co_await uiThread;
        SetBusy(presetId, false);
    }

    Windows::Foundation::IAsyncAction ServerRuntimeService::StopAllAsync()
    {
        if (!m_runtime)
        {
            co_return;
        }
        auto const ids = m_runtime->running_ids();
        for (auto const& id : ids)
        {
            m_busy.insert(id);
        }
        m_changed();
        apartment_context uiThread;
        co_await resume_background();
        m_runtime->stop_all();
        co_await uiThread;
        for (auto const& id : ids)
        {
            m_busy.erase(id);
        }
        m_changed();
    }
}
