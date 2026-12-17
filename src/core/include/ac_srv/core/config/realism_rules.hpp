#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace ac_srv::core
{
    // Realism & Rules: the server_cfg.ini [SERVER] keys for driving assists, multipliers,
    // cut/contact penalties and voting/kick/Blacklist rules. The UI builds its controls from
    // this table; values are edited in the rendered server_cfg.ini text, so every other key
    // survives.

    enum class RealismRuleGroup
    {
        Assists,
        Multipliers,
        Penalties,
        Voting,
    };

    enum class RealismRuleKind
    {
        Toggle,  // "0" or "1"
        Choice,  // one of `choices`
        Integer, // decimal integer within [min, max]
    };

    struct RealismRuleChoice
    {
        std::string_view value;
        std::string_view label_resource_key; // Strings/<lang>/Resources.resw
    };

    struct RealismRule
    {
        std::string_view key; // [SERVER] key
        RealismRuleGroup group;
        RealismRuleKind kind;
        std::string_view default_value; // what acServer.exe uses when the key is absent
        std::int64_t min{};              // Integer only
        std::int64_t max{};              // Integer only
        std::span<const RealismRuleChoice> choices; // Choice only
        std::string_view label_resource_key;
        std::string_view description_resource_key;
    };

    // The rules in display order, grouped.
    [[nodiscard]] std::span<const RealismRule> realism_rules() noexcept;

    // nullptr when the key is not a Realism & Rules setting.
    [[nodiscard]] const RealismRule* find_realism_rule(std::string_view key) noexcept;

    [[nodiscard]] bool is_valid_realism_value(const RealismRule& rule, std::string_view value);

    // The rule's value in server_cfg.ini [SERVER], or its default when the key is absent or invalid.
    [[nodiscard]] std::string realism_rule_value(std::string_view server_cfg, std::string_view key);

    // server_cfg.ini with [SERVER] `key` set to `value`; nothing else changes.
    // Throws std::invalid_argument for an unknown key or an invalid value.
    [[nodiscard]] std::string set_realism_rule(std::string_view server_cfg, std::string_view key, std::string_view value);
}
