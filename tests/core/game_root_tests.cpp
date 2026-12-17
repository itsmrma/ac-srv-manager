#include "library_fixtures.hpp"

#include <ac_srv/core/library/game_root.hpp>

#include <string>
#include <vector>

using namespace ac_srv::core::library;
using namespace library_fixtures;

namespace
{
    // Test adapter for the Steam registry boundary.
    class FixedSteamLocator final : public SteamLocator
    {
    public:
        explicit FixedSteamLocator(std::vector<fs::path> paths) : m_paths{std::move(paths)} {}
        std::vector<fs::path> steam_install_paths() const override { return m_paths; }

    private:
        std::vector<fs::path> m_paths;
    };

    // libraryfolders.vdf as written by current Steam clients (backslashes escaped).
    std::string library_folders_vdf(const std::vector<fs::path>& libraries)
    {
        std::string vdf = "\"libraryfolders\"\n{\n";
        int index = 0;
        for (const auto& library : libraries)
        {
            std::string escaped;
            for (const char c : library.string())
            {
                escaped += c;
                if (c == '\\') escaped += '\\';
            }
            vdf += "\t\"" + std::to_string(index++) + "\"\n\t{\n\t\t\"path\"\t\t\"" + escaped +
                   "\"\n\t\t\"label\"\t\t\"\"\n\t\t\"apps\"\n\t\t{\n\t\t\t\"244210\"\t\t\"12345\"\n\t\t}\n\t}\n";
        }
        return vdf + "}\n";
    }
}

TEST_CASE("A folder with content folders and acServer.exe is a valid Game Root", "[library][game-root]")
{
    TempDir tmp;
    const auto root = tmp / "assettocorsa";
    make_game_root(root);
    add_car(root, "abarth500");
    add_car(root, "bmw_m3_e30");
    add_track(root, "magione");

    const auto inspection = inspect_game_root(root);

    CHECK(inspection.is_valid());
    CHECK(inspection.has_content_folders);
    CHECK(inspection.has_server_executable);
    CHECK(inspection.car_count == 2);
    CHECK(inspection.track_count == 1);
}

TEST_CASE("A Game Root without acServer.exe is reported as invalid", "[library][game-root]")
{
    TempDir tmp;
    make_game_root(tmp.path(), /*with_server_executable*/ false);

    const auto inspection = inspect_game_root(tmp.path());

    CHECK(inspection.has_content_folders);
    CHECK_FALSE(inspection.has_server_executable);
    CHECK_FALSE(inspection.is_valid());
}

TEST_CASE("A missing or unrelated folder is not a Game Root", "[library][game-root]")
{
    TempDir tmp;
    CHECK_FALSE(inspect_game_root(tmp / "does-not-exist").is_valid());
    CHECK_FALSE(inspect_game_root(tmp.path()).is_valid());
}

TEST_CASE("Assetto Corsa is detected in primary and secondary Steam libraries", "[library][game-root][steam]")
{
    TempDir tmp;
    const auto steam = tmp / "Steam";
    const auto secondary = tmp / "D" / "SteamLibrary";
    const auto empty_library = tmp / "E" / "SteamLibrary";
    fs::create_directories(empty_library / "steamapps" / "common");
    make_game_root(steam / "steamapps" / "common" / "assettocorsa");
    make_game_root(secondary / "steamapps" / "common" / "assettocorsa");
    add_car(secondary / "steamapps" / "common" / "assettocorsa", "ks_ferrari_458");
    write_file(steam / "steamapps" / "libraryfolders.vdf", library_folders_vdf({steam, secondary, empty_library}));

    const auto found = detect_game_roots(FixedSteamLocator{{steam}});

    REQUIRE(found.size() == 2);
    CHECK(found[0].path == steam / "steamapps" / "common" / "assettocorsa");
    CHECK(found[1].path == secondary / "steamapps" / "common" / "assettocorsa");
    CHECK(found[1].car_count == 1);
    CHECK(found[0].is_valid());
    CHECK(found[1].is_valid());
}

TEST_CASE("Installations are found through the app manifest install folder", "[library][game-root][steam]")
{
    TempDir tmp;
    const auto steam = tmp / "Steam";
    make_game_root(steam / "steamapps" / "common" / "Assetto Corsa Custom");
    write_file(steam / "steamapps" / "appmanifest_244210.acf",
               "\"AppState\"\n{\n\t\"appid\"\t\t\"244210\"\n\t\"name\"\t\t\"Assetto Corsa\"\n\t\"installdir\"\t\t\"Assetto Corsa Custom\"\n}\n");

    const auto found = detect_game_roots(FixedSteamLocator{{steam}});

    REQUIRE(found.size() == 1);
    CHECK(found[0].path == steam / "steamapps" / "common" / "Assetto Corsa Custom");
}

TEST_CASE("Legacy libraryfolders.vdf entries and duplicate Steam paths are handled", "[library][game-root][steam]")
{
    TempDir tmp;
    const auto steam = tmp / "Steam";
    const auto secondary = tmp / "Games";
    make_game_root(secondary / "steamapps" / "common" / "assettocorsa", /*with_server_executable*/ false);
    std::string escaped;
    for (const char c : secondary.string())
    {
        escaped += c;
        if (c == '\\') escaped += '\\';
    }
    write_file(steam / "steamapps" / "libraryfolders.vdf",
               "\"LibraryFolders\"\n{\n\t\"TimeNextStatsReport\"\t\t\"1600000000\"\n\t\"1\"\t\t\"" + escaped + "\"\n}\n");

    const auto found = detect_game_roots(FixedSteamLocator{{steam, steam}});

    REQUIRE(found.size() == 1);
    CHECK(found[0].path == secondary / "steamapps" / "common" / "assettocorsa");
    CHECK_FALSE(found[0].is_valid());
}

TEST_CASE("Detection without a Steam installation finds nothing", "[library][game-root][steam]")
{
    TempDir tmp;
    CHECK(detect_game_roots(FixedSteamLocator{{}}).empty());
    CHECK(detect_game_roots(FixedSteamLocator{{tmp / "missing"}}).empty());
}
