// The Track & Cars selection of a Server Preset as stored in server_cfg.ini [SERVER]:
// TRACK, CONFIG_TRACK, CARS and LEGAL_TYRES, and how it compares with the Mod Library.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/preset_store.hpp>

#include <string>
#include <vector>

using namespace ac_srv::core;

namespace
{
    using Strings = std::vector<std::string>;
}

TEST_CASE("The content selection is read from server_cfg.ini [SERVER]", "[config][content]")
{
    const auto selection = read_content_selection("[SERVER]\r\n"
                                                  "NAME=My server\r\n"
                                                  "CARS=abarth500;bmw_m3_e30; ;ks_ferrari_488_gt3;\r\n"
                                                  "TRACK=ks_nordschleife\r\n"
                                                  "CONFIG_TRACK = endurance \r\n"
                                                  "LEGAL_TYRES=SM;ST\r\n"
                                                  "\r\n"
                                                  "[RACE]\r\n"
                                                  "TRACK=not_this_one\r\n");

    CHECK(selection.track == "ks_nordschleife");
    CHECK(selection.config_track == "endurance");
    CHECK(selection.cars == Strings{"abarth500", "bmw_m3_e30", "ks_ferrari_488_gt3"});
    CHECK(selection.legal_tyres == Strings{"SM", "ST"});
}

TEST_CASE("A new preset has an empty content selection", "[config][content]")
{
    const auto selection = read_content_selection(default_preset_config("Test").server_cfg);

    CHECK(selection.track.empty());
    CHECK(selection.config_track.empty());
    CHECK(selection.cars.empty());
    CHECK(selection.legal_tyres.empty());
}

TEST_CASE("Writing a content selection changes only its four keys", "[config][content]")
{
    const std::string before = "[SERVER]\r\n"
                               "NAME=My server\r\n"
                               "CARS=abarth500\r\n"
                               "; keep this comment\r\n"
                               "CONFIG_TRACK=\r\n"
                               "TRACK=magione\r\n"
                               "UNKNOWN_KEY=kept\r\n"
                               "LEGAL_TYRES=\r\n"
                               "\r\n"
                               "[RACE]\r\n"
                               "LAPS=5\r\n";

    const auto after = write_content_selection(
        before, {.track = "ks_nordschleife", .config_track = "endurance", .cars = {"bmw_m3_e30", "ks_ferrari_488_gt3"}, .legal_tyres = {"SM", "H"}});

    CHECK(after == "[SERVER]\r\n"
                   "NAME=My server\r\n"
                   "CARS=bmw_m3_e30;ks_ferrari_488_gt3\r\n"
                   "; keep this comment\r\n"
                   "CONFIG_TRACK=endurance\r\n"
                   "TRACK=ks_nordschleife\r\n"
                   "UNKNOWN_KEY=kept\r\n"
                   "LEGAL_TYRES=SM;H\r\n"
                   "\r\n"
                   "[RACE]\r\n"
                   "LAPS=5\r\n");
}

TEST_CASE("Missing selection keys are added at the end of [SERVER]", "[config][content]")
{
    const auto after = write_content_selection("[SERVER]\nNAME=x\n\n[RACE]\nLAPS=5\n",
                                               {.track = "magione", .cars = {"abarth500"}});

    CHECK(after == "[SERVER]\nNAME=x\nTRACK=magione\nCONFIG_TRACK=\nCARS=abarth500\nLEGAL_TYRES=\n\n[RACE]\nLAPS=5\n");
    CHECK(write_content_selection("", {.track = "magione"}) == "[SERVER]\nTRACK=magione\nCONFIG_TRACK=\nCARS=\nLEGAL_TYRES=\n");
}

TEST_CASE("A CSP minimum-version TRACK prefix is understood and kept", "[config][content]")
{
    const std::string cfg = "[SERVER]\nTRACK=csp/2651/../ks_vallelunga\nCONFIG_TRACK=club_circuit\n";

    const auto selection = read_content_selection(cfg);
    CHECK(selection.track == "ks_vallelunga");

    auto changed = selection;
    changed.track = "magione";
    changed.config_track.clear();
    CHECK(write_content_selection(cfg, changed) == "[SERVER]\nTRACK=csp/2651/../magione\nCONFIG_TRACK=\nCARS=\nLEGAL_TYRES=\n");
}

TEST_CASE("A selection round-trips unchanged when nothing was edited", "[config][content]")
{
    const std::string cfg = "[SERVER]\r\nCARS=a;b\r\nTRACK=t\r\nCONFIG_TRACK=l\r\nLEGAL_TYRES=SM\r\n";
    CHECK(write_content_selection(cfg, read_content_selection(cfg)) == cfg);
}

TEST_CASE("Selected cars, tracks, layouts and tyres missing from the Mod Library are reported, not dropped", "[config][content]")
{
    library::Car abarth;
    abarth.id = "abarth500";
    abarth.tyre_compounds = {{"ST", "Street"}, {"SM", "Semislicks"}};
    library::Track nords;
    nords.id = "ks_nordschleife";
    nords.layouts.push_back({.id = "endurance", .name = "Endurance"});
    const std::vector<library::Car> cars{abarth};
    const std::vector<library::Track> tracks{nords};

    SECTION("everything present")
    {
        const ContentSelection selection{.track = "ks_nordschleife", .config_track = "endurance", .cars = {"abarth500"}, .legal_tyres = {"SM"}};
        const auto missing = find_missing_content(selection, cars, tracks);
        CHECK_FALSE(missing.any());
    }
    SECTION("missing car, unknown layout and a compound no selected car offers")
    {
        const ContentSelection selection{
            .track = "ks_nordschleife", .config_track = "touristenfahrten", .cars = {"abarth500", "deleted_mod"}, .legal_tyres = {"SM", "H"}};
        const auto missing = find_missing_content(selection, cars, tracks);
        CHECK(missing.any());
        CHECK_FALSE(missing.track);
        CHECK(missing.layout);
        CHECK(missing.cars == Strings{"deleted_mod"});
        CHECK(missing.legal_tyres == Strings{"H"});
    }
    SECTION("missing track; an empty selection is not missing anything")
    {
        const auto missing = find_missing_content({.track = "gone_track"}, cars, tracks);
        CHECK(missing.track);
        CHECK_FALSE(missing.layout);
        CHECK_FALSE(find_missing_content({}, cars, tracks).any());
    }
}
