#pragma once

#include "RealismRulesPage.g.h"

namespace winrt::AcSrvApp::implementation
{
    // Realism & Rules: driving assists, multipliers, cut/contact penalties and voting/kick/
    // Blacklist rules of the active Server Preset, built from ac_srv::core::realism_rules().
    struct RealismRulesPage : RealismRulesPageT<RealismRulesPage>
    {
        RealismRulesPage();

    private:
        void Build();

        std::int64_t m_subscription{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct RealismRulesPage : RealismRulesPageT<RealismRulesPage, implementation::RealismRulesPage>
    {
    };
}
