#pragma once

#include "CspPage.g.h"

#include <functional>
#include <string>
#include <vector>

namespace winrt::AcSrvApp::implementation
{
    // CSP Extensions: the minimum CSP version and core options encoded in TRACK, the structured
    // csp_extra_options.ini rules, the raw csp_extra_options.ini editor and the Mod Download Links
    // of the active Server Preset. Structured controls and the raw editor edit the same text, so
    // custom sections and unknown keys survive either way.
    struct CspPage : CspPageT<CspPage>
    {
        CspPage();

    private:
        void BuildAll();
        void BuildRules();
        void BuildRequirement();
        void BuildLinks();
        void LoadRaw();
        // Reflects the TRACK requirement in the requirement editors.
        void UpdateRequirement();
        // Stores csp_extra_options.ini text edited by a structured control.
        void ApplyOptions(std::string text);

        std::int64_t m_subscription{};
        bool m_loadingRaw{};
        bool m_rulesStale{};
        Microsoft::UI::Xaml::Controls::ToggleSwitch m_require{nullptr};
        Microsoft::UI::Xaml::Controls::NumberBox m_minVersion{nullptr};
        Microsoft::UI::Xaml::Controls::ToggleSwitch m_carPhysics{nullptr};
        Microsoft::UI::Xaml::Controls::ToggleSwitch m_trackPhysics{nullptr};
        Microsoft::UI::Xaml::Controls::ToggleSwitch m_hidePitCrew{nullptr};
        Microsoft::UI::Xaml::Controls::TextBlock m_trackValue{nullptr};
        // Refreshes the content.json preview on the Mod Download Links tab.
        std::function<void()> m_updateExport;
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct CspPage : CspPageT<CspPage, implementation::CspPage>
    {
    };
}
