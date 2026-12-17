#include "pch.h"
#include "RealismRulesPage.xaml.h"
#if __has_include("RealismRulesPage.g.cpp")
#include "RealismRulesPage.g.cpp"
#endif

#include "PresetSession.h"
#include "SettingsCards.h"
#include "Strings.h"

#include <ac_srv/core/config/realism_rules.hpp>

#include <algorithm>
#include <array>
#include <utility>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
using ac_srv::core::RealismRule;
using ac_srv::core::RealismRuleGroup;
using ac_srv::core::RealismRuleKind;
namespace Cards = ::AcSrvApp::SettingsCards;

namespace
{
    constexpr std::array kGroups{
        std::pair{RealismRuleGroup::Assists, L"Rules_Group_Assists"},
        std::pair{RealismRuleGroup::Multipliers, L"Rules_Group_Multipliers"},
        std::pair{RealismRuleGroup::Penalties, L"Rules_Group_Penalties"},
        std::pair{RealismRuleGroup::Voting, L"Rules_Group_Voting"},
    };

    void Apply(std::string_view key, std::string const& value)
    {
        auto& session = PresetSession::Current();
        if (ac_srv::core::realism_rule_value(session.Working().server_cfg, key) == value)
        {
            return; // unchanged: don't add a key acServer.exe already defaults to
        }
        try
        {
            session.Edit(&ac_srv::core::PresetConfig::server_cfg,
                         ac_srv::core::set_realism_rule(session.Working().server_cfg, key, value));
        }
        catch (std::invalid_argument const&)
        {
            // Editors only offer valid values; ignore anything else.
        }
    }

    UIElement MakeEditor(RealismRule const& rule, std::string const& value)
    {
        auto const key = rule.key;
        switch (rule.kind)
        {
        case RealismRuleKind::Toggle:
            return Cards::MakeToggle(value == "1", [key](bool on) { Apply(key, on ? "1" : "0"); });
        case RealismRuleKind::Choice:
        {
            std::vector<hstring> labels;
            int selected = -1;
            for (std::size_t i = 0; i < rule.choices.size(); ++i)
            {
                labels.push_back(::AcSrvApp::Strings::Get(rule.choices[i].label_resource_key));
                if (rule.choices[i].value == value)
                {
                    selected = static_cast<int>(i);
                }
            }
            auto const choices = rule.choices;
            return Cards::MakeChoice(labels, selected, [key, choices](int index) {
                Apply(key, std::string{choices[static_cast<std::size_t>(index)].value});
            });
        }
        case RealismRuleKind::Integer:
        default:
            return Cards::MakeNumber(std::stoi(value), static_cast<int>(rule.min), static_cast<int>(rule.max),
                                     [key](int number) { Apply(key, std::to_string(number)); });
        }
    }
}

namespace winrt::AcSrvApp::implementation
{
    RealismRulesPage::RealismRulesPage()
    {
        InitializeComponent();

        Loaded([this](auto&&, auto&&) {
            m_subscription = PresetSession::Current().Subscribe([this](PresetChange change) {
                if (::AcSrvApp::HasFlag(change, PresetChange::Content))
                {
                    Build();
                }
            });
            Build();
        });
        Unloaded([this](auto&&, auto&&) { PresetSession::Current().Unsubscribe(m_subscription); });
    }

    void RealismRulesPage::Build()
    {
        Cards::SetLoading(true);
        Body().Children().Clear();
        Cards::AddPageHeader(Body(), L"Nav_Rules", L"Rules_Subtitle");

        auto const& serverCfg = PresetSession::Current().Working().server_cfg;
        for (auto const& [group, titleKey] : kGroups)
        {
            auto const cards = Cards::AddGroup(Body(), ::AcSrvApp::Strings::Get(std::wstring_view{titleKey}));
            for (auto const& rule : ac_srv::core::realism_rules())
            {
                if (rule.group != group)
                {
                    continue;
                }
                auto const value = ac_srv::core::realism_rule_value(serverCfg, rule.key);
                Cards::AddTextCard(cards, ::AcSrvApp::Strings::Get(rule.label_resource_key),
                               ::AcSrvApp::Strings::Get(rule.description_resource_key), MakeEditor(rule, value));
            }
        }
        Cards::SetLoading(false);
    }
}
