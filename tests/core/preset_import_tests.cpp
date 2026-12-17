// Importing existing servers into new Server Presets: server_cfg.ini + entry_list.ini pairs and
// Content Manager server presets, read from real temporary folders.
#include <catch_amalgamated.hpp>

#include "library_fixtures.hpp"

#include <ac_srv/core/preset_import.hpp>
#include <ac_srv/core/preset_store.hpp>

#include <string>

using namespace library_fixtures;
using ac_srv::core::ContentManagerPreset;
using ac_srv::core::PresetImportError;
using ac_srv::core::PresetStore;

namespace
{
    // Shaped like a Kunos/Content Manager server_cfg.ini, including keys the app does not model.
    const std::string kServerCfg = "[SERVER]\r\nNAME=Friday League\r\nCARS=abarth500\r\nTRACK=magione\r\n"
                                   "WELCOME_MESSAGE=\r\nNUM_THREADS=2\r\n\r\n[FTP]\r\nHOST=\r\n";
    const std::string kEntryList = "[CAR_0]\r\nMODEL=abarth500\r\nSKIN=red\r\n";
}

TEST_CASE("A server_cfg.ini + entry_list.ini pair imports as written", "[import]")
{
    TempDir dir;
    write_file(dir / "cfg" / "server_cfg.ini", kServerCfg);
    write_file(dir / "cfg" / "entry_list.ini", kEntryList);

    const auto imported = ac_srv::core::import_server_cfg_pair(dir / "cfg" / "server_cfg.ini", dir / "cfg" / "entry_list.ini");

    CHECK(imported.name == "Friday League");
    CHECK(imported.config.server_cfg == kServerCfg);
    CHECK(imported.config.entry_list == kEntryList);
    CHECK(imported.config.welcome_message.empty());
    CHECK(imported.config.csp_extra_options.empty());
}

TEST_CASE("Importing a pair reads the Welcome Message from acServer's working directory", "[import]")
{
    TempDir dir;
    write_file(dir / "server" / "cfg" / "server_cfg.ini",
               "[SERVER]\nNAME=Hotlap\nWELCOME_MESSAGE=cfg\\welcome.txt\nTRACK=magione\n");
    write_file(dir / "server" / "cfg" / "entry_list.ini", kEntryList);
    write_file(dir / "server" / "cfg" / "welcome.txt", "Be nice\r\nNo wrecking");

    const auto imported = ac_srv::core::import_server_cfg_pair(dir / "server" / "cfg" / "server_cfg.ini",
                                                               dir / "server" / "cfg" / "entry_list.ini");

    CHECK(imported.config.welcome_message == "Be nice\r\nNo wrecking");
    // The preset owns its Welcome Message from now on.
    CHECK(imported.config.server_cfg == "[SERVER]\nNAME=Hotlap\nWELCOME_MESSAGE=welcome_message.txt\nTRACK=magione\n");
}

TEST_CASE("An absolute WELCOME_MESSAGE that no longer exists is cleared on import", "[import]")
{
    TempDir dir;
    const auto missing = (dir / "gone" / "welcome.txt").string();
    write_file(dir / "server_cfg.ini", "[SERVER]\nNAME=\nWELCOME_MESSAGE=" + missing + "\n");
    write_file(dir / "entry_list.ini", "");

    const auto imported = ac_srv::core::import_server_cfg_pair(dir / "server_cfg.ini", dir / "entry_list.ini");

    CHECK(imported.config.server_cfg == "[SERVER]\nNAME=\nWELCOME_MESSAGE=\n");
    CHECK(imported.name == dir.path().filename().string()); // no NAME: the folder holding the pair
}

TEST_CASE("Importing a pair with an unreadable file fails without creating anything", "[import]")
{
    TempDir dir;
    write_file(dir / "server_cfg.ini", kServerCfg);
    CHECK_THROWS_AS(ac_srv::core::import_server_cfg_pair(dir / "server_cfg.ini", dir / "missing_entry_list.ini"),
                    PresetImportError);
    CHECK_THROWS_AS(ac_srv::core::import_server_cfg_pair(dir / "nope.ini", dir / "server_cfg.ini"), PresetImportError);
}

TEST_CASE("Content Manager server presets are found under the Game Root's server/presets", "[import]")
{
    TempDir game_root;
    make_game_root(game_root.path());
    write_file(game_root / "server" / "presets" / "SERVER_01" / "server_cfg.ini", "[SERVER]\nNAME=Drift Night\n");
    write_file(game_root / "server" / "presets" / "SERVER_00" / "server_cfg.ini", "[SERVER]\nNAME=\n");
    write_file(game_root / "server" / "presets" / "notes" / "readme.txt", "not a preset");

    const auto presets = ac_srv::core::find_content_manager_presets(game_root.path());

    const auto folder = game_root / "server" / "presets";
    CHECK(presets == std::vector<ContentManagerPreset>{{"SERVER_00", folder / "SERVER_00"},
                                                       {"Drift Night", folder / "SERVER_01"}});
    CHECK(ac_srv::core::find_content_manager_presets(game_root / "missing").empty());
}

TEST_CASE("A Content Manager preset imports its CSP options, Mod Download Links, Blacklist and Welcome Message", "[import]")
{
    TempDir game_root;
    make_game_root(game_root.path());
    const auto folder = game_root / "server" / "presets" / "SERVER_02";
    const std::string server_cfg = "[SERVER]\nNAME=CM Lobby\nTRACK=csp/2144/../magione\nWELCOME_MESSAGE=" +
                                   (folder / "welcome.txt").string() + "\n\n[__CM_SERVER]\nDETAILS_MODE=1\n";
    write_file(folder / "server_cfg.ini", server_cfg);
    write_file(folder / "entry_list.ini", kEntryList);
    write_file(folder / "welcome.txt", "Hello from CM");
    write_file(folder / "csp_extra_options.ini", "[EXTRA_RULES]\nALLOW_WRONG_WAY=1\n");
    write_file(folder / "cm_content" / "content.json", R"({"cars":{"abarth500":{"url":"https://x.example/a.zip"}}})");
    write_file(folder / "blacklist.txt", "76561198000000001\n");

    const auto imported = ac_srv::core::import_content_manager_preset(folder);

    CHECK(imported.name == "CM Lobby");
    CHECK(imported.config.server_cfg ==
          "[SERVER]\nNAME=CM Lobby\nTRACK=csp/2144/../magione\nWELCOME_MESSAGE=welcome_message.txt\n\n[__CM_SERVER]\nDETAILS_MODE=1\n");
    CHECK(imported.config.entry_list == kEntryList);
    CHECK(imported.config.welcome_message == "Hello from CM");
    CHECK(imported.config.csp_extra_options == "[EXTRA_RULES]\nALLOW_WRONG_WAY=1\n");
    CHECK(imported.config.cm_content == R"({"cars":{"abarth500":{"url":"https://x.example/a.zip"}}})");
    CHECK(imported.config.blacklist == "76561198000000001\n");
}

TEST_CASE("A Content Manager preset without an entry list imports an empty Entry List", "[import]")
{
    TempDir dir;
    write_file(dir / "SERVER_00" / "server_cfg.ini", kServerCfg);
    const auto imported = ac_srv::core::import_content_manager_preset(dir / "SERVER_00");
    CHECK(imported.config.entry_list.empty());
    CHECK_THROWS_AS(ac_srv::core::import_content_manager_preset(dir / "nothing_here"), PresetImportError);
}

TEST_CASE("An imported preset is stored as a new committed Server Preset", "[import][preset]")
{
    TempDir dir;
    write_file(dir / "cfg" / "server_cfg.ini", kServerCfg);
    write_file(dir / "cfg" / "entry_list.ini", kEntryList);
    const auto imported = ac_srv::core::import_server_cfg_pair(dir / "cfg" / "server_cfg.ini", dir / "cfg" / "entry_list.ini");

    PresetStore store{dir / "presets"};
    const auto id = store.create_from(imported.name, imported.config);

    REQUIRE(store.list().size() == 1);
    CHECK(store.list()[0].name == "Friday League");
    CHECK_FALSE(store.is_modified(id));
    CHECK(store.committed(id) == imported.config);
}
