#pragma once

#include "WeatherGripPage.g.h"

#include <ac_srv/core/config/weather_grip.hpp>

#include <functional>
#include <vector>

namespace winrt::AcSrvApp::implementation
{
    // Weather & Grip: Sun Angle with its clock readout, time multiplier, Dynamic Track grip and
    // the Weather Slots (vanilla Weather Profiles or CSP/Sol/Pure descriptors) of the active
    // Server Preset.
    struct WeatherGripPage : WeatherGripPageT<WeatherGripPage>
    {
        WeatherGripPage();

    private:
        using Settings = ac_srv::core::WeatherGrip;

        void Build();
        void BuildSlot(std::size_t index, Settings const& settings);
        // Reads the working server_cfg.ini, applies `change` and stores the result as a draft edit.
        void Apply(std::function<void(Settings&)> const& change);
        void UpdateStates(Settings const& settings);

        std::vector<std::function<void(Settings const&)>> m_states;
        std::int64_t m_subscription{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct WeatherGripPage : WeatherGripPageT<WeatherGripPage, implementation::WeatherGripPage>
    {
    };
}
