#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/config/csp_extensions.hpp>

#include <stdexcept>
#include <string>

using ac_srv::core::CspRequirement;
using ac_srv::core::CspTrack;

TEST_CASE("A plain TRACK carries no CSP requirement", "[csp]")
{
    const auto track = CspTrack::parse("ks_nurburgring");
    CHECK(track.track == "ks_nurburgring");
    CHECK(track.requirement == CspRequirement{});
    CHECK(track.render() == "ks_nurburgring");
}

TEST_CASE("The minimum CSP version prefix of TRACK decodes and encodes", "[csp]")
{
    const auto track = CspTrack::parse("csp/2144/../ks_nurburgring");
    CHECK(track.track == "ks_nurburgring");
    CHECK(track.requirement.min_version == 2144);
    CHECK(track.requirement.options == 0);
    CHECK(track.render() == "csp/2144/../ks_nurburgring");

    CHECK(CspTrack{"rt_suzuka", {1937, 0}}.render() == "csp/1937/../rt_suzuka");
}

TEST_CASE("CSP core options of TRACK decode to extended physics and hidden pit crew flags", "[csp]")
{
    // Option letters from the CSP server extra options documentation:
    // B = custom car physics, C = custom track physics, D = both, E = hide pit crew,
    // H = hide pit crew with custom car and track physics.
    const auto both = CspTrack::parse("csp/2651/../D/../rt_suzuka");
    CHECK(both.track == "rt_suzuka");
    CHECK(both.requirement.min_version == 2651);
    CHECK(both.requirement.custom_car_physics());
    CHECK(both.requirement.custom_track_physics());
    CHECK_FALSE(both.requirement.hide_pit_crew());

    const auto pit_crew = CspTrack::parse("csp/2651/../E/../rt_suzuka");
    CHECK(pit_crew.requirement.hide_pit_crew());
    CHECK_FALSE(pit_crew.requirement.custom_car_physics());

    CspRequirement requirement{2651, 0};
    requirement.set_custom_car_physics(true);
    CHECK(CspTrack{"rt_suzuka", requirement}.render() == "csp/2651/../B/../rt_suzuka");
    requirement.set_custom_track_physics(true);
    requirement.set_hide_pit_crew(true);
    CHECK(CspTrack{"rt_suzuka", requirement}.render() == "csp/2651/../H/../rt_suzuka");
    requirement.set_custom_car_physics(false);
    CHECK(CspTrack{"rt_suzuka", requirement}.render() == "csp/2651/../G/../rt_suzuka");
}

TEST_CASE("Writing the CSP requirement keeps the selected Track and every other key", "[csp]")
{
    const std::string server_cfg = "[SERVER]\r\nNAME=Club night ; comment\r\nTRACK = ks_vallelunga\r\nCONFIG_TRACK=club_circuit\r\n";

    const auto required = ac_srv::core::write_csp_requirement(server_cfg, {2144, 1});
    CHECK(required == "[SERVER]\r\nNAME=Club night ; comment\r\nTRACK = csp/2144/../B/../ks_vallelunga\r\nCONFIG_TRACK=club_circuit\r\n");
    CHECK(ac_srv::core::read_csp_requirement(required) == CspRequirement{2144, 1});

    // The Track & Cars selection never sees the prefix, and changing the track keeps it.
    const auto selection = ac_srv::core::read_content_selection(required);
    CHECK(selection.track == "ks_vallelunga");
    CHECK(selection.config_track == "club_circuit");
    auto changed = selection;
    changed.track = "ks_brands_hatch";
    CHECK(ac_srv::core::read_csp_requirement(ac_srv::core::write_content_selection(required, changed)) == CspRequirement{2144, 1});

    // Dropping the requirement restores the bare track id.
    CHECK(ac_srv::core::write_csp_requirement(required, {}) == server_cfg);
}

TEST_CASE("An unchanged CSP requirement leaves TRACK untouched", "[csp]")
{
    // A spelling the codec would render differently is not rewritten unless the requirement changes.
    const std::string server_cfg = "[SERVER]\nTRACK=csp/02144/../ks_vallelunga\n";
    CHECK(ac_srv::core::write_csp_requirement(server_cfg, {2144, 0}) == server_cfg);
    CHECK(ac_srv::core::write_csp_requirement(server_cfg, {2200, 0}) == "[SERVER]\nTRACK=csp/2200/../ks_vallelunga\n");
}

namespace
{
    const ac_srv::core::CspRule& rule(std::string_view section, std::string_view key)
    {
        const auto* found = ac_srv::core::find_csp_rule(section, key);
        REQUIRE(found != nullptr);
        return *found;
    }
}

TEST_CASE("Structured CSP rules read csp_extra_options.ini, defaulting absent or invalid values", "[csp]")
{
    const std::string csp_extra_options = "[EXTRA_RULES]\n"
                                          "ALLOW_WRONG_WAY = 1 ; drive either way\n"
                                          "HIDE_MAP = maybe\n"
                                          "[PITS_SPEED_LIMITER]\n"
                                          "SPEED_KMH=60\n"
                                          "SPEEDING_PENALTY=TELEPORT_TO_PITS\n";

    CHECK(ac_srv::core::csp_rule_value(csp_extra_options, rule("EXTRA_RULES", "ALLOW_WRONG_WAY")) == "1");
    CHECK(ac_srv::core::csp_rule_value(csp_extra_options, rule("extra_rules", "hide_map")) == "0");
    CHECK(ac_srv::core::csp_rule_value(csp_extra_options, rule("PITS_SPEED_LIMITER", "SPEED_KMH")) == "60");
    CHECK(ac_srv::core::csp_rule_value(csp_extra_options, rule("PITS_SPEED_LIMITER", "SPEEDING_PENALTY")) == "TELEPORT_TO_PITS");
    CHECK(ac_srv::core::csp_rule_value(csp_extra_options, rule("PITS_SPEED_LIMITER", "KEEP_COLLISIONS")) == "0");
    CHECK(ac_srv::core::csp_rule_value("", rule("PITS_SPEED_LIMITER", "SPEED_KMH")) == "80");
}

TEST_CASE("Structured CSP edits merge into csp_extra_options.ini and keep custom sections and keys", "[csp]")
{
    const std::string raw = "; written by hand\r\n"
                            "[EXTRA_RULES]\r\n"
                            "ALLOW_WRONG_WAY=0\r\n"
                            "REQUIRED_MODULES = lighting_fx, weather_fx\r\n"
                            "\r\n"
                            "[CUSTOM_COLLISIONS]\r\n"
                            "SOFT_CFM = 0.0001\r\n";

    auto edited = ac_srv::core::set_csp_rule(raw, rule("EXTRA_RULES", "ALLOW_WRONG_WAY"), "1");
    edited = ac_srv::core::set_csp_rule(edited, rule("EXTRA_RULES", "DISABLE_RAIN_PHYSICS"), "1");
    edited = ac_srv::core::set_csp_rule(edited, rule("CHAT", "SERVER_MESSAGES_ONLY"), "1");

    CHECK(edited == "; written by hand\r\n"
                    "[EXTRA_RULES]\r\n"
                    "ALLOW_WRONG_WAY=1\r\n"
                    "REQUIRED_MODULES = lighting_fx, weather_fx\r\n"
                    "DISABLE_RAIN_PHYSICS=1\r\n"
                    "\r\n"
                    "[CUSTOM_COLLISIONS]\r\n"
                    "SOFT_CFM = 0.0001\r\n"
                    "\r\n"
                    "[CHAT]\r\n"
                    "SERVER_MESSAGES_ONLY=1\r\n");

    // A raw edit is what the structured controls show next.
    CHECK(ac_srv::core::csp_rule_value(edited, rule("CHAT", "SERVER_MESSAGES_ONLY")) == "1");
}

TEST_CASE("Structured CSP edits add nothing for defaults and clear an unset choice", "[csp]")
{
    CHECK(ac_srv::core::set_csp_rule("", rule("EXTRA_RULES", "ALLOW_WRONG_WAY"), "0").empty());
    CHECK(ac_srv::core::set_csp_rule("", rule("PITS_SPEED_LIMITER", "SPEED_KMH"), "80").empty());
    CHECK(ac_srv::core::set_csp_rule("[PITS_SPEED_LIMITER]\nSPEED_KMH=60\n", rule("PITS_SPEED_LIMITER", "SPEED_KMH"), "80") ==
          "[PITS_SPEED_LIMITER]\nSPEED_KMH=80\n");

    const std::string penalty = "[PITS_SPEED_LIMITER]\nSPEEDING_PENALTY=DRIVE_THROUGH\nSPEED_KMH=60\n";
    CHECK(ac_srv::core::set_csp_rule(penalty, rule("PITS_SPEED_LIMITER", "SPEEDING_PENALTY"), "") ==
          "[PITS_SPEED_LIMITER]\nSPEED_KMH=60\n");
}

TEST_CASE("Structured CSP edits reject unknown values", "[csp]")
{
    CHECK_THROWS_AS(ac_srv::core::set_csp_rule("", rule("EXTRA_RULES", "ALLOW_WRONG_WAY"), "2"), std::invalid_argument);
    CHECK_THROWS_AS(ac_srv::core::set_csp_rule("", rule("PITS_SPEED_LIMITER", "SPEED_KMH"), "fast"), std::invalid_argument);
    CHECK_THROWS_AS(ac_srv::core::set_csp_rule("", rule("PITS_SPEED_LIMITER", "SPEEDING_PENALTY"), "BAN"), std::invalid_argument);
    CHECK(ac_srv::core::find_csp_rule("EXTRA_RULES", "NOT_A_RULE") == nullptr);
}

TEST_CASE("csp_extra_options.ini reaches clients hidden at the end of the Welcome Message", "[csp]")
{
    // CSP reads the options from the Welcome Message: 32 tabs, "$CSP0:", then the zlib stream of
    // the INI text in base64 without padding. Expected bytes from Python's zlib.compress(data, 0).
    const std::string tabs(32, '\t');
    CHECK(ac_srv::core::welcome_message_with_csp_options("Welcome!", "[EXTRA_RULES]\nALLOW_WRONG_WAY=1\n") ==
          "Welcome!" + tabs + "$CSP0:eAEBIADf/1tFWFRSQV9SVUxFU10KQUxMT1dfV1JPTkdfV0FZPTEKoV4JZA");

    // Without options the Welcome Message is left alone.
    CHECK(ac_srv::core::welcome_message_with_csp_options("Welcome!", " \r\n") == "Welcome!");
}
