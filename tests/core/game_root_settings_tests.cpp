#include "library_fixtures.hpp"

#include <ac_srv/core/library/game_root_settings.hpp>

using namespace ac_srv::core::library;
using namespace library_fixtures;

TEST_CASE("A saved Game Root is loaded back", "[library][settings]")
{
    TempDir tmp;
    const auto settings = tmp / "ac-srv-manager" / "library_settings.json";
    const auto root = tmp / "Steam Library" / "assettocorsa \xC3\xA8";

    save_game_root(settings, fs::path{u8"C:\\Games\\Assetto Corsa \u00e8"});
    CHECK(load_saved_game_root(settings) == fs::path{u8"C:\\Games\\Assetto Corsa \u00e8"});

    save_game_root(settings, root);
    CHECK(load_saved_game_root(settings) == root);
}

TEST_CASE("Nothing is loaded when no Game Root was saved or the file is corrupt", "[library][settings]")
{
    TempDir tmp;
    CHECK_FALSE(load_saved_game_root(tmp / "missing.json").has_value());

    write_file(tmp / "corrupt.json", "{ not json");
    CHECK_FALSE(load_saved_game_root(tmp / "corrupt.json").has_value());
}

TEST_CASE("Setup is required until a valid Game Root is saved", "[library][settings]")
{
    TempDir tmp;
    const auto settings = tmp / "library_settings.json";
    const auto root = tmp / "assettocorsa";

    CHECK(game_root_setup_required(settings));

    make_game_root(root, /*with_server_executable*/ false);
    save_game_root(settings, root);
    CHECK(game_root_setup_required(settings));

    make_game_root(root);
    CHECK_FALSE(game_root_setup_required(settings));

    fs::remove_all(root);
    CHECK(game_root_setup_required(settings));
}
