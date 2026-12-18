#pragma once

#include "LiveMonitorPage.g.h"

#include <ac_srv/core/runtime/console_stream.hpp>
#include <ac_srv/core/runtime/live_monitor.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace winrt::AcSrvApp::implementation
{
    // Live Console & Monitor: the Console Stream of one Server Instance with search, severity
    // filters, auto-scroll, copy and save, plus the instance's Start/Stop/Restart commands.
    // Live telemetry joins this page with the UDP Plugin Relay.
    struct LiveMonitorPage : LiveMonitorPageT<LiveMonitorPage>
    {
        LiveMonitorPage();

    private:
        void RebuildPicker();
        void SelectInstance(std::string const& presetId);
        void UpdateStatus();
        void Refilter();
        void PollConsole();
        void Append(std::vector<ac_srv::core::ConsoleLine> const& lines);
        void UpdateFooter();
        [[nodiscard]] ac_srv::core::ConsoleFilter CurrentFilter();
        [[nodiscard]] std::vector<ac_srv::core::ConsoleLine> SelectedOrShownLines();
        fire_and_forget OnStartStop();
        fire_and_forget OnRestart();
        fire_and_forget OnSave();
        void OnCopy();
        void PollLive();
        void RenderLive(std::optional<ac_srv::core::LiveSnapshot> const& live);
        fire_and_forget OnBan(int carId, std::string name);
        void OnSendChat();

        std::string m_presetId;
        std::shared_ptr<ac_srv::core::ConsoleStream> m_console;
        std::uint64_t m_lastSequence = 0;
        std::vector<ac_srv::core::ConsoleLine> m_shown; // parallel to the list items
        Windows::Foundation::Collections::IObservableVector<Windows::Foundation::IInspectable> m_items{nullptr};
        Microsoft::UI::Dispatching::DispatcherQueueTimer m_pollTimer{nullptr};
        Microsoft::UI::Dispatching::DispatcherQueueTimer m_searchTimer{nullptr};
        winrt::event_token m_runtimeToken{};
        std::int64_t m_presetSubscription{};
        std::string m_liveRenderedFor;
        std::wstring m_driversSignature;
        std::wstring m_pickerSignature;
        std::wstring m_chatSignature;
        bool m_updatingPicker{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct LiveMonitorPage : LiveMonitorPageT<LiveMonitorPage, implementation::LiveMonitorPage>
    {
    };
}
