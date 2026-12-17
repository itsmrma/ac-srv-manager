// Realism & Rules: assists, multipliers, cut/contact penalties and voting/kick/Blacklist rules
// read from and written into the [SERVER] section of the rendered server_cfg.ini text.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/realism_rules.hpp>
#include <ac_srv/core/preset_store.hpp>

#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>

using namespace ac_srv::core;

TEST_CASE("Realism & Rules cover every assist, multiplier, penalty and voting key", "[rules]")
{
    std::map<RealismRuleGroup, std::vector<std::string>> keys;
    for (const auto& rule : realism_rules())
    {
        keys[rule.group].emplace_back(rule.key);
    }

    CHECK(keys[RealismRuleGroup::Assists] == std::vector<std::string>{"ABS_ALLOWED", "TC_ALLOWED", "STABILITY_ALLOWED",
                                                                       "AUTOCLUTCH_ALLOWED", "TYRE_BLANKETS_ALLOWED",
                                                                       "FORCE_VIRTUAL_MIRROR"});
    CHECK(keys[RealismRuleGroup::Multipliers] == std::vector<std::string>{"FUEL_RATE", "DAMAGE_MULTIPLIER", "TYRE_WEAR_RATE"});
    CHECK(keys[RealismRuleGroup::Penalties] ==
          std::vector<std::string>{"ALLOWED_TYRES_OUT", "MAX_CONTACTS_PER_KM", "RACE_GAS_PENALTY_DISABLED"});
    CHECK(keys[RealismRuleGroup::Voting] ==
          std::vector<std::string>{"KICK_QUORUM", "VOTING_QUORUM", "VOTE_DURATION", "BLACKLIST_MODE"});
}

TEST_CASE("Realism & Rules values are read from a new Server Preset, with defaults for absent keys", "[rules]")
{
    const auto server_cfg = default_preset_config("Test").server_cfg;
    CHECK(realism_rule_value(server_cfg, "ABS_ALLOWED") == "1");
    CHECK(realism_rule_value(server_cfg, "FORCE_VIRTUAL_MIRROR") == "1");
    CHECK(realism_rule_value(server_cfg, "TYRE_WEAR_RATE") == "100");
    CHECK(realism_rule_value(server_cfg, "BLACKLIST_MODE") == "1");
    CHECK(realism_rule_value(server_cfg, "MAX_CONTACTS_PER_KM") == "5"); // absent: acServer falls back to 5
    CHECK(realism_rule_value(server_cfg, "RACE_GAS_PENALTY_DISABLED") == "0"); // absent
}

TEST_CASE("Every Realism & Rules setting survives a round trip through server_cfg.ini", "[rules]")
{
    const std::map<std::string, std::string> values{
        {"ABS_ALLOWED", "2"},       {"TC_ALLOWED", "0"},          {"STABILITY_ALLOWED", "1"},
        {"AUTOCLUTCH_ALLOWED", "1"}, {"TYRE_BLANKETS_ALLOWED", "1"}, {"FORCE_VIRTUAL_MIRROR", "0"},
        {"FUEL_RATE", "250"},       {"DAMAGE_MULTIPLIER", "40"},  {"TYRE_WEAR_RATE", "300"},
        {"ALLOWED_TYRES_OUT", "3"}, {"MAX_CONTACTS_PER_KM", "5"}, {"RACE_GAS_PENALTY_DISABLED", "1"},
        {"KICK_QUORUM", "70"},      {"VOTING_QUORUM", "60"},      {"VOTE_DURATION", "30"},
        {"BLACKLIST_MODE", "2"},
    };
    REQUIRE(values.size() == realism_rules().size());

    auto server_cfg = default_preset_config("Test").server_cfg;
    for (const auto& [key, value] : values)
    {
        server_cfg = set_realism_rule(server_cfg, key, value);
    }
    for (const auto& [key, value] : values)
    {
        INFO(key);
        CHECK(realism_rule_value(server_cfg, key) == value);
    }
}

TEST_CASE("Setting a rule rewrites only its line", "[rules]")
{
    const std::string original = "[SERVER]\r\nNAME=x\r\nABS_ALLOWED = 1\r\nCUSTOM=1\r\n\r\n[RACE]\r\nLAPS=5\r\n";
    CHECK(set_realism_rule(original, "ABS_ALLOWED", "0") == "[SERVER]\r\nNAME=x\r\nABS_ALLOWED = 0\r\nCUSTOM=1\r\n\r\n[RACE]\r\nLAPS=5\r\n");
    CHECK(set_realism_rule(original, "VOTE_DURATION", "25") ==
          "[SERVER]\r\nNAME=x\r\nABS_ALLOWED = 1\r\nCUSTOM=1\r\nVOTE_DURATION=25\r\n\r\n[RACE]\r\nLAPS=5\r\n");
}

TEST_CASE("Realism & Rules values are validated against the rule", "[rules]")
{
    const auto& abs = *find_realism_rule("ABS_ALLOWED");
    CHECK(is_valid_realism_value(abs, "2"));
    CHECK_FALSE(is_valid_realism_value(abs, "3"));

    const auto& mirror = *find_realism_rule("FORCE_VIRTUAL_MIRROR");
    CHECK(is_valid_realism_value(mirror, "0"));
    CHECK_FALSE(is_valid_realism_value(mirror, "yes"));

    const auto& damage = *find_realism_rule("DAMAGE_MULTIPLIER");
    CHECK(is_valid_realism_value(damage, "0"));
    CHECK(is_valid_realism_value(damage, "100"));
    CHECK_FALSE(is_valid_realism_value(damage, "101"));
    CHECK_FALSE(is_valid_realism_value(damage, "-1"));
    CHECK_FALSE(is_valid_realism_value(damage, ""));

    CHECK(is_valid_realism_value(*find_realism_rule("MAX_CONTACTS_PER_KM"), "-1"));
    CHECK(is_valid_realism_value(*find_realism_rule("MAX_CONTACTS_PER_KM"), "255")); // acServer: "max 255"
    CHECK_FALSE(is_valid_realism_value(*find_realism_rule("MAX_CONTACTS_PER_KM"), "256"));
    CHECK(find_realism_rule("NAME") == nullptr);

    const auto server_cfg = default_preset_config("Test").server_cfg;
    CHECK_THROWS_AS(set_realism_rule(server_cfg, "DAMAGE_MULTIPLIER", "500"), std::invalid_argument);
    CHECK_THROWS_AS(set_realism_rule(server_cfg, "NAME", "x"), std::invalid_argument);
    CHECK(realism_rule_value("[SERVER]\nFUEL_RATE=lots\n", "FUEL_RATE") == "100");
}
