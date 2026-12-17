#pragma once

#include <ac_srv/core/app_settings.hpp>
#include <ac_srv/core/runtime/server_runtime.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace AcSrvApp
{
    // App-wide owner of the Server Runtime: one Server Instance per Server Preset, run from the
    // preset's working configuration in its Runtime Stage. Start and Restart run the Preflight
    // Check first. Lives for the whole process; use from the UI thread.
    class ServerRuntimeService
    {
    public:
        static ServerRuntimeService& Current();

        void Initialize(winrt::Microsoft::UI::Dispatching::DispatcherQueue const& dispatcher);

        [[nodiscard]] ac_srv::core::InstanceState State(std::string const& presetId) const;
        [[nodiscard]] bool IsRunning(std::string const& presetId) const;
        // A start, restart or stop of the preset is in progress.
        [[nodiscard]] bool IsBusy(std::string const& presetId) const;
        [[nodiscard]] std::size_t RunningCount() const;
        [[nodiscard]] std::shared_ptr<ac_srv::core::ConsoleStream> Console(std::string const& presetId);

        // Preflight Check (errors block, warnings ask), then stage and launch in the background.
        // Dialogs appear on `root`.
        winrt::Windows::Foundation::IAsyncAction StartAsync(winrt::Microsoft::UI::Xaml::XamlRoot root, std::string presetId);
        winrt::Windows::Foundation::IAsyncAction RestartAsync(winrt::Microsoft::UI::Xaml::XamlRoot root, std::string presetId);
        winrt::Windows::Foundation::IAsyncAction StopAsync(std::string presetId);
        winrt::Windows::Foundation::IAsyncAction StopAllAsync();

        // Live telemetry and admin commands of a running instance (see ServerRuntime).
        [[nodiscard]] std::optional<ac_srv::core::LiveSnapshot> Live(std::string const& presetId) const;
        bool BroadcastChat(std::string const& presetId, std::string_view text);
        bool Kick(std::string const& presetId, int carId);
        bool NextSession(std::string const& presetId);
        bool RestartSession(std::string const& presetId);
        // Kicks the driver and bans their GUID into the active stage and the preset's Blacklist.
        // Returns false when the GUID was unknown (the driver is kicked anyway).
        bool Ban(std::string const& presetId, int carId);

        // What closing the window does while servers run.
        [[nodiscard]] ac_srv::core::CloseAction CloseAction() const noexcept { return m_settings.close_action; }
        void SetCloseAction(ac_srv::core::CloseAction action);

        // Raised on the UI thread whenever an instance's status or busy state changes.
        winrt::event_token Changed(winrt::delegate<> const& handler) { return m_changed.add(handler); }
        void Changed(winrt::event_token const& token) noexcept { m_changed.remove(token); }

    private:
        ServerRuntimeService() = default;
        winrt::Windows::Foundation::IAsyncAction LaunchAsync(winrt::Microsoft::UI::Xaml::XamlRoot root, std::string presetId, bool restart);
        void QueueNotify();
        void SetBusy(std::string const& presetId, bool busy);

        std::unique_ptr<ac_srv::core::ServerRuntime> m_runtime;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{nullptr};
        std::set<std::string> m_busy;
        std::filesystem::path m_settingsFile;
        ac_srv::core::AppSettings m_settings;
        std::atomic<bool> m_notifyQueued{false};
        winrt::event<winrt::delegate<>> m_changed;
    };
}
