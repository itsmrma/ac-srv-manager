// Tyre compound extraction during a Library Refresh: compounds come from the car's
// tyres.ini, read either from the unpacked data/ folder or from the packed data.acd.
#include "library_fixtures.hpp"

#include <ac_srv/core/library/mod_library.hpp>

#include <string>
#include <utility>
#include <vector>

using namespace ac_srv::core::library;
using namespace library_fixtures;

namespace
{
    // tyres.ini in the shape Kunos ships it: [FRONT] is the default compound, [FRONT_n] the
    // others; [REAR*] repeat the same names.
    constexpr std::string_view kTwoCompoundTyres = "[HEADER]\r\nVERSION=10\r\n\r\n"
                                                   "[COMPOUND_DEFAULT]\r\nINDEX=1\r\n\r\n"
                                                   "[FRONT]\r\nNAME=Street\r\nSHORT_NAME=ST\r\nWIDTH=0.205\r\n\r\n"
                                                   "[REAR]\r\nNAME=Street\r\nSHORT_NAME=ST\r\n\r\n"
                                                   "[THERMAL_FRONT]\r\nSURFACE_TRANSFER=0.0080\r\n\r\n"
                                                   "[FRONT_1]\r\nNAME=Semislicks\r\nSHORT_NAME=SM\t\t; comment\r\n\r\n"
                                                   "[REAR_1]\r\nNAME=Semislicks\r\nSHORT_NAME=SM\r\n";

    std::vector<std::pair<std::string, std::string>> compounds_of(const Car& car)
    {
        std::vector<std::pair<std::string, std::string>> result;
        for (const auto& c : car.tyre_compounds) result.emplace_back(c.short_name, c.name);
        return result;
    }
}

TEST_CASE("Tyre compounds are read from an unpacked data folder", "[library][tyres]")
{
    TempDir tmp;
    const auto root = tmp / "ac";
    make_game_root(root);
    add_car(root, "bmw_m3_e30");
    write_file(root / "content/cars/bmw_m3_e30/data/tyres.ini", kTwoCompoundTyres);

    ModLibrary library{tmp / "library.sqlite3"};
    library.refresh(root, RefreshMode::Incremental);

    const auto car = library.find_car("bmw_m3_e30");
    REQUIRE(car);
    CHECK(compounds_of(*car) == std::vector<std::pair<std::string, std::string>>{{"ST", "Street"}, {"SM", "Semislicks"}});
    CHECK(car->diagnostics.empty());
}

TEST_CASE("Tyre compounds are decoded from a packed data.acd", "[library][tyres]")
{
    TempDir tmp;
    const auto root = tmp / "ac";
    make_game_root(root);
    add_car(root, "abarth500");
    write_file(root / "content/cars/abarth500/data.acd",
               pack_acd(kAbarth500AcdKey, {{"aero.ini", "[HEADER]\r\nVERSION=3\r\n"}, {"tyres.ini", std::string{kTwoCompoundTyres}}}));
    // Newer archives start with a -1111 version header.
    add_car(root, "ks_ferrari_488_gt3");
    write_file(root / "content/cars/ks_ferrari_488_gt3/data.acd",
               pack_acd(kFerrari488Gt3AcdKey, {{"tyres.ini", single_compound_tyres("S", "Slick Soft")}}, /*with_header*/ true));

    ModLibrary library{tmp / "library.sqlite3"};
    library.refresh(root, RefreshMode::Incremental);

    const auto abarth = library.find_car("abarth500");
    REQUIRE(abarth);
    CHECK(compounds_of(*abarth) == std::vector<std::pair<std::string, std::string>>{{"ST", "Street"}, {"SM", "Semislicks"}});
    CHECK(abarth->diagnostics.empty());
    const auto ferrari = library.find_car("ks_ferrari_488_gt3");
    REQUIRE(ferrari);
    CHECK(compounds_of(*ferrari) == std::vector<std::pair<std::string, std::string>>{{"S", "Slick Soft"}});
}

TEST_CASE("Unpacked data takes precedence over data.acd for tyre compounds", "[library][tyres]")
{
    TempDir tmp;
    const auto root = tmp / "ac";
    make_game_root(root);
    add_car(root, "abarth500");
    write_file(root / "content/cars/abarth500/data.acd",
               pack_acd(kAbarth500AcdKey, {{"tyres.ini", single_compound_tyres("ST", "Street")}}));
    write_file(root / "content/cars/abarth500/data/tyres.ini", single_compound_tyres("SV", "Vintage"));

    ModLibrary library{tmp / "library.sqlite3"};
    library.refresh(root, RefreshMode::Incremental);

    CHECK(compounds_of(library.find_car("abarth500").value()) == std::vector<std::pair<std::string, std::string>>{{"SV", "Vintage"}});
}

TEST_CASE("A data.acd packed for another folder name leaves the car without compounds and reports it", "[library][tyres]")
{
    TempDir tmp;
    const auto root = tmp / "ac";
    make_game_root(root);
    add_car(root, "my_renamed_mod", R"({"name": "Renamed"})");
    // Packed with the abarth500 key, so the folder name no longer decodes it.
    write_file(root / "content/cars/my_renamed_mod/data.acd",
               pack_acd(kAbarth500AcdKey, {{"tyres.ini", std::string{kTwoCompoundTyres}}}));

    ModLibrary library{tmp / "library.sqlite3"};
    library.refresh(root, RefreshMode::Incremental);

    const auto car = library.find_car("my_renamed_mod");
    REQUIRE(car);
    CHECK(car->name == "Renamed");
    CHECK(car->tyre_compounds.empty());
    REQUIRE(car->diagnostics.size() == 1);
    CHECK(car->diagnostics[0].file == root / "content/cars/my_renamed_mod/data.acd");
}

TEST_CASE("An incremental Library Refresh picks up changed compounds and the cache keeps them", "[library][tyres]")
{
    TempDir tmp;
    const auto root = tmp / "ac";
    const auto cache = tmp / "library.sqlite3";
    make_game_root(root);
    add_car(root, "bmw_m3_e30");
    const auto tyres = root / "content/cars/bmw_m3_e30/data/tyres.ini";
    write_file(tyres, single_compound_tyres("SM", "Semislicks"));

    {
        ModLibrary library{cache};
        library.refresh(root, RefreshMode::Incremental);
        write_file(tyres, kTwoCompoundTyres);
        touch_later(tyres);
        const auto summary = library.refresh(root, RefreshMode::Incremental);
        CHECK(summary.updated == 1);
    }

    ModLibrary reopened{cache};
    REQUIRE(reopened.load_cached(root));
    CHECK(compounds_of(reopened.find_car("bmw_m3_e30").value()) ==
          std::vector<std::pair<std::string, std::string>>{{"ST", "Street"}, {"SM", "Semislicks"}});
}
