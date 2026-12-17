#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/config/csp_extensions.hpp>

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
