#include <ac_srv/core/config/realism_rules.hpp>

#include <ac_srv/core/config/ini_document.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <stdexcept>

namespace ac_srv::core
{
    namespace
    {
        using Group = RealismRuleGroup;
        using Kind = RealismRuleKind;

        constexpr std::string_view kServer = "SERVER";

        // ABS_ALLOWED / TC_ALLOWED.
        constexpr std::array kAssistChoices{
            RealismRuleChoice{"0", "Rules_Assist_Denied"},
            RealismRuleChoice{"1", "Rules_Assist_Factory"},
            RealismRuleChoice{"2", "Rules_Assist_Forced"},
        };

        constexpr std::array kBlacklistChoices{
            RealismRuleChoice{"0", "Rules_BlacklistMode_Kick"},
            RealismRuleChoice{"1", "Rules_BlacklistMode_UntilRestart"},
            RealismRuleChoice{"2", "Rules_BlacklistMode_Blacklist"},
        };

        constexpr RealismRule toggle(std::string_view key, Group group, std::string_view default_value,
                                     std::string_view label, std::string_view description)
        {
            return {key, group, Kind::Toggle, default_value, 0, 1, {}, label, description};
        }

        constexpr RealismRule integer(std::string_view key, Group group, std::string_view default_value, std::int64_t min,
                                      std::int64_t max, std::string_view label, std::string_view description)
        {
            return {key, group, Kind::Integer, default_value, min, max, {}, label, description};
        }

        constexpr RealismRule choice(std::string_view key, Group group, std::string_view default_value,
                                     std::span<const RealismRuleChoice> choices, std::string_view label,
                                     std::string_view description)
        {
            return {key, group, Kind::Choice, default_value, 0, 0, choices, label, description};
        }

        constexpr std::array kRules{
            choice("ABS_ALLOWED", Group::Assists, "1", kAssistChoices, "Rules_Abs_Label", "Rules_Abs_Description"),
            choice("TC_ALLOWED", Group::Assists, "1", kAssistChoices, "Rules_Tc_Label", "Rules_Tc_Description"),
            toggle("STABILITY_ALLOWED", Group::Assists, "0", "Rules_Stability_Label", "Rules_Stability_Description"),
            toggle("AUTOCLUTCH_ALLOWED", Group::Assists, "0", "Rules_AutoClutch_Label", "Rules_AutoClutch_Description"),
            toggle("TYRE_BLANKETS_ALLOWED", Group::Assists, "0", "Rules_TyreBlankets_Label", "Rules_TyreBlankets_Description"),
            toggle("FORCE_VIRTUAL_MIRROR", Group::Assists, "1", "Rules_VirtualMirror_Label", "Rules_VirtualMirror_Description"),

            integer("FUEL_RATE", Group::Multipliers, "100", 0, 1000, "Rules_FuelRate_Label", "Rules_FuelRate_Description"),
            integer("DAMAGE_MULTIPLIER", Group::Multipliers, "100", 0, 100, "Rules_Damage_Label", "Rules_Damage_Description"),
            integer("TYRE_WEAR_RATE", Group::Multipliers, "100", 0, 1000, "Rules_TyreWear_Label", "Rules_TyreWear_Description"),

            integer("ALLOWED_TYRES_OUT", Group::Penalties, "2", -1, 4, "Rules_TyresOut_Label", "Rules_TyresOut_Description"),
            integer("MAX_CONTACTS_PER_KM", Group::Penalties, "-1", -1, 100, "Rules_Contacts_Label", "Rules_Contacts_Description"),
            toggle("RACE_GAS_PENALTY_DISABLED", Group::Penalties, "0", "Rules_GasPenalty_Label", "Rules_GasPenalty_Description"),

            integer("KICK_QUORUM", Group::Voting, "85", 0, 100, "Rules_KickQuorum_Label", "Rules_KickQuorum_Description"),
            integer("VOTING_QUORUM", Group::Voting, "80", 0, 100, "Rules_VotingQuorum_Label", "Rules_VotingQuorum_Description"),
            integer("VOTE_DURATION", Group::Voting, "20", 0, 600, "Rules_VoteDuration_Label", "Rules_VoteDuration_Description"),
            choice("BLACKLIST_MODE", Group::Voting, "1", kBlacklistChoices, "Rules_BlacklistMode_Label",
                   "Rules_BlacklistMode_Description"),
        };
    }

    std::span<const RealismRule> realism_rules() noexcept
    {
        return kRules;
    }

    const RealismRule* find_realism_rule(std::string_view key) noexcept
    {
        const auto it = std::ranges::find(kRules, key, &RealismRule::key);
        return it == kRules.end() ? nullptr : &*it;
    }

    bool is_valid_realism_value(const RealismRule& rule, std::string_view value)
    {
        if (rule.kind == RealismRuleKind::Choice)
        {
            return std::ranges::any_of(rule.choices, [&](const RealismRuleChoice& c) { return c.value == value; });
        }
        std::int64_t number = 0;
        const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), number);
        if (value.empty() || ec != std::errc{} || ptr != value.data() + value.size())
        {
            return false;
        }
        return number >= rule.min && number <= rule.max;
    }

    std::string realism_rule_value(std::string_view server_cfg, std::string_view key)
    {
        const auto* rule = find_realism_rule(key);
        if (!rule)
        {
            return {};
        }
        const auto value = IniDocument::parse(server_cfg).get(kServer, key);
        if (!value || !is_valid_realism_value(*rule, *value))
        {
            return std::string{rule->default_value};
        }
        return *value;
    }

    std::string set_realism_rule(std::string_view server_cfg, std::string_view key, std::string_view value)
    {
        const auto* rule = find_realism_rule(key);
        if (!rule)
        {
            throw std::invalid_argument{"Not a Realism & Rules key: " + std::string{key}};
        }
        if (!is_valid_realism_value(*rule, value))
        {
            throw std::invalid_argument{"Invalid value for " + std::string{key} + ": " + std::string{value}};
        }
        auto ini = IniDocument::parse(server_cfg);
        ini.set(kServer, key, value);
        return ini.render();
    }
}
