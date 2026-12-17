#include "library_fixtures.hpp"

#include <ac_srv/core/library/mod_library.hpp>

#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

using namespace ac_srv::core::library;
using namespace library_fixtures;

namespace
{
    template <typename Item>
    std::vector<std::string> ids(const std::vector<Item>& items)
    {
        std::vector<std::string> result;
        for (const auto& item : items) result.push_back(item.id);
        return result;
    }

    // A Game Root with two cars (one with two skins), a single-layout track,
    // a multi-layout track and two weather profiles.
    struct LibraryFixture
    {
        TempDir tmp;
        fs::path root = tmp / "assettocorsa";
        fs::path cache = tmp / "cache" / "library.sqlite3";

        LibraryFixture()
        {
            make_game_root(root);
            add_car(root, "abarth500", R"({"name": "Abarth 500 EsseEsse", "brand": "Abarth", "class": "street", "tags": ["#small sports", "fwd"]})");
            write_file(root / "content/cars/abarth500/data.acd",
                       pack_acd(kAbarth500AcdKey, {{"tyres.ini", single_compound_tyres("ST", "Street")}}));
            write_file(root / "content/cars/abarth500/ui/badge.png", "png");
            add_skin(root, "abarth500", "0_white_scorpion", R"({"skinname": "White Scorpion", "drivername": "", "number": "0"})");
            write_file(root / "content/cars/abarth500/skins/0_white_scorpion/preview.jpg", "jpg");
            add_skin(root, "abarth500", "1_red", R"({"skinname": "Red", "team": "Scuderia", "number": 7})");
            add_car(root, "bmw_m3_e30", R"({"name": "BMW M3 E30", "brand": "BMW", "class": "race"})");
            fs::create_directories(root / "content/cars/bmw_m3_e30/data");

            add_track(root, "magione", R"({"name": "Magione", "length": "2507", "pitboxes": "18", "country": "Italy"})");
            write_file(root / "content/tracks/magione/ui/preview.png", "png");
            write_file(root / "content/tracks/magione/ui/outline.png", "png");
            add_track_layout(root, "ks_nordschleife", "nordschleife", R"({"name": "Nordschleife", "length": "20832", "pitboxes": "24"})");
            add_track_layout(root, "ks_nordschleife", "endurance", R"({"name": "Nordschleife - Endurance", "length": "25378", "pitboxes": 120})");

            add_weather(root, "3_clear", "Clear ; name of the weather as it will appear in the launcher menus");
            add_weather(root, "7_heavy_clouds", "Heavy Clouds");
        }
    };
}

TEST_CASE("A Library Refresh indexes cars, skins, tracks, layouts and weather profiles", "[library][scan]")
{
    LibraryFixture f;
    ModLibrary library{f.cache};

    const auto summary = library.refresh(f.root, RefreshMode::Incremental);

    CHECK(summary.added == 6);
    CHECK(library.game_root() == f.root);
    CHECK(ids(library.cars()) == std::vector<std::string>{"abarth500", "bmw_m3_e30"});

    const auto abarth = library.find_car("abarth500");
    REQUIRE(abarth);
    CHECK(abarth->name == "Abarth 500 EsseEsse");
    CHECK(abarth->brand == "Abarth");
    CHECK(abarth->car_class == "street");
    CHECK(abarth->tags == std::vector<std::string>{"#small sports", "fwd"});
    CHECK(abarth->has_data_acd);
    CHECK_FALSE(abarth->has_data_folder);
    CHECK(abarth->badge == f.root / "content/cars/abarth500/ui/badge.png");
    REQUIRE(abarth->skins.size() == 2);
    CHECK(abarth->skins[0].id == "0_white_scorpion");
    CHECK(abarth->skins[0].name == "White Scorpion");
    CHECK(abarth->skins[0].preview == f.root / "content/cars/abarth500/skins/0_white_scorpion/preview.jpg");
    CHECK(abarth->skins[1].name == "Red");
    CHECK(abarth->skins[1].team == "Scuderia");
    CHECK(abarth->skins[1].number == "7");
    CHECK(abarth->skins[1].preview.empty());
    CHECK(library.find_car("bmw_m3_e30").value().has_data_folder);

    CHECK(ids(library.tracks()) == std::vector<std::string>{"ks_nordschleife", "magione"});
    const auto magione = library.find_track("magione");
    REQUIRE(magione);
    REQUIRE(magione->layouts.size() == 1);
    CHECK(magione->name == "Magione");
    CHECK(magione->layouts[0].id.empty());
    CHECK(magione->layouts[0].pitboxes == 18);
    CHECK(magione->layouts[0].length == "2507");
    CHECK(magione->layouts[0].country == "Italy");
    CHECK(magione->layouts[0].preview == f.root / "content/tracks/magione/ui/preview.png");
    CHECK(magione->layouts[0].outline == f.root / "content/tracks/magione/ui/outline.png");

    const auto nords = library.find_track("ks_nordschleife");
    REQUIRE(nords);
    REQUIRE(ids(nords->layouts) == std::vector<std::string>{"endurance", "nordschleife"});
    CHECK(nords->layouts[0].name == "Nordschleife - Endurance");
    CHECK(nords->layouts[0].pitboxes == 120);
    CHECK(nords->layouts[1].pitboxes == 24);

    const auto weather = library.weather_profiles();
    REQUIRE(ids(weather) == std::vector<std::string>{"3_clear", "7_heavy_clouds"});
    CHECK(weather[0].name == "Clear");
    CHECK(weather[1].name == "Heavy Clouds");
    CHECK(library.diagnostics().empty());
}

TEST_CASE("Malformed metadata never hides a mod and is reported as a diagnostic", "[library][scan]")
{
    TempDir tmp;
    const auto root = tmp / "ac";
    make_game_root(root);
    // Stock Kunos style: BOM, literal newlines inside a string, trailing comma.
    add_car(root, "ks_porsche_911", "\xEF\xBB\xBF{\r\n\t\"name\": \"Porsche 911\",\r\n\t\"description\": \"Line one<br/>\r\n\r\n\tLine two\",\r\n\t\"brand\": \"Porsche\",\r\n}");
    add_car(root, "broken_mod", "this is { not json at all");
    fs::create_directories(root / "content/cars/no_ui_mod");
    add_track(root, "nurburgring", "{\"name\": \"N\xFC" "rburgring\", // GP\n \"pitboxes\": \"30\",}");

    ModLibrary library{tmp / "cache.sqlite3"};
    library.refresh(root, RefreshMode::Incremental);

    CHECK(ids(library.cars()) == std::vector<std::string>{"broken_mod", "ks_porsche_911", "no_ui_mod"});
    CHECK(library.find_car("ks_porsche_911").value().name == "Porsche 911");
    CHECK(library.find_car("ks_porsche_911").value().brand == "Porsche");
    CHECK(library.find_car("broken_mod").value().name == "broken_mod");
    CHECK(library.find_car("no_ui_mod").value().name == "no_ui_mod");
    CHECK(library.find_track("nurburgring").value().name == "N\xC3\xBC" "rburgring");
    CHECK(library.find_track("nurburgring").value().layouts.at(0).pitboxes == 30);

    std::vector<fs::path> reported;
    for (const auto& diagnostic : library.diagnostics())
    {
        CHECK_FALSE(diagnostic.message.empty());
        reported.push_back(diagnostic.file);
    }
    auto reported_file = [&](const fs::path& file) { return std::ranges::find(reported, file) != reported.end(); };
    CHECK(reported_file(root / "content/cars/ks_porsche_911/ui/ui_car.json"));
    CHECK(reported_file(root / "content/cars/broken_mod/ui/ui_car.json"));
    CHECK(reported_file(root / "content/cars/no_ui_mod/ui/ui_car.json"));
    CHECK(reported_file(root / "content/tracks/nurburgring/ui/ui_track.json"));
    CHECK_FALSE(library.find_car("broken_mod").value().diagnostics.empty());
}

TEST_CASE("The cached index is available at startup without reading the Game Root", "[library][cache]")
{
    LibraryFixture f;
    std::vector<Car> scanned_cars;
    {
        ModLibrary first_run{f.cache};
        first_run.refresh(f.root, RefreshMode::Incremental);
        scanned_cars = first_run.cars();
    }

    ModLibrary next_start{f.cache};
    REQUIRE(next_start.load_cached(f.root));
    CHECK(next_start.cars() == scanned_cars);
    CHECK(next_start.tracks().size() == 2);
    CHECK(next_start.weather_profiles().size() == 2);

    const auto summary = next_start.refresh(f.root, RefreshMode::Incremental);
    CHECK(summary.unchanged == 6);
    CHECK(summary.scanned == 0);
    CHECK(summary.added + summary.updated + summary.removed == 0);
}

TEST_CASE("There is no cached index for a Game Root that was never scanned", "[library][cache]")
{
    LibraryFixture f;
    {
        ModLibrary library{f.cache};
        library.refresh(f.root, RefreshMode::Incremental);
    }
    ModLibrary library{f.cache};
    CHECK_FALSE(library.load_cached(f.tmp / "another_root"));
    CHECK(library.cars().empty());
}

TEST_CASE("An incremental refresh applies added, modified and removed mods in place", "[library][cache][refresh]")
{
    LibraryFixture f;
    ModLibrary library{f.cache};
    library.refresh(f.root, RefreshMode::Incremental);

    add_car(f.root, "ks_ferrari_458", R"({"name": "Ferrari 458 Italia"})");                  // added
    const auto bmw_ui = f.root / "content/cars/bmw_m3_e30/ui/ui_car.json";
    write_file(bmw_ui, R"({"name": "BMW M3 E30 Group A", "brand": "BMW"})");                  // modified
    touch_later(bmw_ui);
    add_skin(f.root, "abarth500", "2_blue", R"({"skinname": "Blue"})");                       // new skin
    fs::remove_all(f.root / "content/tracks/magione");                                         // removed
    fs::remove_all(f.root / "content/weather/7_heavy_clouds");                                 // removed

    const auto summary = library.refresh(f.root, RefreshMode::Incremental);

    CHECK(summary.added == 1);
    CHECK(summary.updated == 2);
    CHECK(summary.removed == 2);
    CHECK(summary.unchanged == 2);
    CHECK(summary.scanned == 3);
    CHECK(ids(library.cars()) == std::vector<std::string>{"abarth500", "bmw_m3_e30", "ks_ferrari_458"});
    CHECK(library.find_car("bmw_m3_e30").value().name == "BMW M3 E30 Group A");
    CHECK(library.find_car("abarth500").value().skins.size() == 3);
    CHECK(ids(library.tracks()) == std::vector<std::string>{"ks_nordschleife"});
    CHECK(ids(library.weather_profiles()) == std::vector<std::string>{"3_clear"});

    // The cache reflects the refreshed index on the next start.
    ModLibrary next_start{f.cache};
    REQUIRE(next_start.load_cached(f.root));
    CHECK(next_start.cars() == library.cars());
    CHECK(next_start.tracks() == library.tracks());
}

TEST_CASE("A layout added to a track is picked up by an incremental refresh", "[library][cache][refresh]")
{
    LibraryFixture f;
    ModLibrary library{f.cache};
    library.refresh(f.root, RefreshMode::Incremental);

    add_track_layout(f.root, "ks_nordschleife", "touristenfahrten", R"({"name": "Nordschleife - Tourist"})");
    const auto summary = library.refresh(f.root, RefreshMode::Incremental);

    CHECK(summary.updated == 1);
    CHECK(library.find_track("ks_nordschleife").value().layouts.size() == 3);
}

TEST_CASE("A full rescan re-reads every mod, including changes invisible to timestamps", "[library][cache][refresh]")
{
    LibraryFixture f;
    ModLibrary library{f.cache};
    library.refresh(f.root, RefreshMode::Incremental);

    // Same size and same timestamp: an incremental refresh cannot notice this edit.
    const auto ui = f.root / "content/cars/bmw_m3_e30/ui/ui_car.json";
    const auto stamp = fs::last_write_time(ui);
    write_file(ui, R"({"name": "BMW M3 E30", "brand": "BMW", "class": "RACE"})");
    fs::last_write_time(ui, stamp);

    const auto incremental = library.refresh(f.root, RefreshMode::Incremental);
    CHECK(incremental.scanned == 0);
    CHECK(library.find_car("bmw_m3_e30").value().car_class == "race");

    const auto full = library.refresh(f.root, RefreshMode::Full);
    CHECK(full.scanned == 6);
    CHECK(full.unchanged == 0);
    CHECK(full.added + full.updated == 6);
    CHECK(library.find_car("bmw_m3_e30").value().car_class == "RACE");
}

TEST_CASE("Refreshing a different Game Root replaces the whole index", "[library][cache][refresh]")
{
    LibraryFixture f;
    const auto other = f.tmp / "other_install";
    make_game_root(other);
    add_car(other, "rss_formula", R"({"name": "Formula RSS"})");

    ModLibrary library{f.cache};
    library.refresh(f.root, RefreshMode::Incremental);
    const auto summary = library.refresh(other, RefreshMode::Incremental);

    CHECK(summary.added == 1);
    CHECK(summary.removed == 6);
    CHECK(library.game_root() == other);
    CHECK(ids(library.cars()) == std::vector<std::string>{"rss_formula"});
    CHECK(library.tracks().empty());

    ModLibrary next_start{f.cache};
    CHECK(next_start.load_cached(other));
    CHECK_FALSE(next_start.load_cached(f.root));
}

TEST_CASE("An asynchronous refresh reports progress and completes the index", "[library][refresh]")
{
    LibraryFixture f;
    for (int i = 0; i < 40; ++i)
    {
        add_car(f.root, "mod_car_" + std::to_string(100 + i), R"({"name": "Mod"})");
    }
    ModLibrary library{f.cache};
    std::atomic<std::size_t> last_total{0};
    std::atomic<std::size_t> calls{0};

    auto pending = library.refresh_async(f.root, RefreshMode::Full, [&](std::size_t, std::size_t total) {
        last_total = total;
        ++calls;
    });
    const auto summary = pending.get();

    CHECK(summary.added == 46);
    CHECK(library.cars().size() == 42);
    CHECK(last_total == 46);
    CHECK(calls > 0);
}
