#pragma once

#include "LiveMonitorPage.g.h"

#include <ac_srv/core/runtime/console_stream.hpp>

#include <memory>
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

        std::string m_presetId;
        std::shared_ptr<ac_srv::core::ConsoleStream> m_console;
        std::uint64_t m_lastSequence = 0;
        std::vector<ac_srv::core::ConsoleLine> m_shown; // parallel to the list items
        Windows::Foundation::Collections::IObservableVector<Windows::Foundation::IInspectable> m_items{nullptr};
        Microsoft::UI::Dispatching::DispatcherQueueTimer m_pollTimer{nullptr};
        Microsoft::UI::Dispatching::DispatcherQueueTimer m_searchTimer{nullptr};
        winrt::event_token m_runtimeToken{};
        std::int64_t m_presetSubscription{};
        bool m_updatingPicker{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct LiveMonitorPage : LiveMonitorPageT<LiveMonitorPage, implementation::LiveMonitorPage>
    {
    };
}
