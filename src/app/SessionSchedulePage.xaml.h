#pragma once

#include "SessionSchedulePage.g.h"

#include <ac_srv/core/config/session_schedule.hpp>

#include <functional>
#include <vector>

namespace winrt::AcSrvApp::implementation
{
    // Session Schedule: pickup/booking mode, loop mode, start rule, pit window, reversed grid,
    // timers and the Booking, Practice, Qualifying and Race sessions of the active Server Preset.
    struct SessionSchedulePage : SessionSchedulePageT<SessionSchedulePage>
    {
        SessionSchedulePage();

    private:
        using Schedule = ac_srv::core::SessionSchedule;

        void Build();
        // Reads the working server_cfg.ini, applies `change` and stores the result as a draft edit.
        void Apply(std::function<void(Schedule&)> const& change);
        // Enables, hides and re-syncs the editors that depend on other settings.
        void UpdateStates(Schedule const& schedule);

        // Called by UpdateStates(); registered while building the page.
        std::vector<std::function<void(Schedule const&)>> m_states;
        std::int64_t m_subscription{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct SessionSchedulePage : SessionSchedulePageT<SessionSchedulePage, implementation::SessionSchedulePage>
    {
    };
}
