// Stage & Export pipeline: Runtime Stages and Windows/Linux Server Packages built from a Server
// Preset and a fixture Game Root in real temporary directories.
#include <catch_amalgamated.hpp>

#include "library_fixtures.hpp"
#include "zip_reader.hpp"

#include <ac_srv/core/stage/stage_export.hpp>

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

namespace fs = std::filesystem;
using namespace library_fixtures;
using ac_srv::core::PresetConfig;
using ac_srv::core::ServerPlatform;
using ac_srv::core::StageGap;
using ac_srv::core::StageGapKind;
using ac_srv::core::StagePlan;

namespace
{
    std::string read_file(const fs::path& file)
    {
        std::ifstream in{file, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    // Every regular file below `root`, as generic relative paths.
    std::set<std::string> files_below(const fs::path& root)
    {
        std::set<std::string> files;
        for (const auto& entry : fs::recursive_directory_iterator(root))
        {
            if (entry.is_regular_file())
            {
                files.insert(fs::relative(entry.path(), root).generic_string());
            }
        }
        return files;
    }

    PresetConfig preset(std::string server_cfg, std::string entry_list = {})
    {
        PresetConfig config;
        config.server_cfg = std::move(server_cfg);
        config.entry_list = std::move(entry_list);
        return config;
    }

    // A Game Root with one car (packed data), one single-layout track and Kunos' system surfaces.
    void make_basic_root(const fs::path& root)
    {
        make_game_root(root);
        write_file(root / "server" / "acServer", "\x7f" "ELF");
        write_file(root / "system" / "data" / "surfaces.ini", "[SURFACE_0]\nKEY=ROAD\n");
        add_car(root, "abarth500");
        write_file(root / "content" / "cars" / "abarth500" / "data.acd", "ACD-abarth");
        write_file(root / "content" / "cars" / "abarth500" / "abarth500.kn5", "huge model");
        add_track(root, "magione");
        write_file(root / "content" / "tracks" / "magione" / "models.ini", "[MODEL_0]\nFILE=magione.kn5\n");
        write_file(root / "content" / "tracks" / "magione" / "data" / "surfaces.ini", "[SURFACE_0]\nKEY=MAGIONE\n");
        write_file(root / "content" / "tracks" / "magione" / "data" / "drs_zones.ini", "[ZONE_0]\n");
        write_file(root / "content" / "tracks" / "magione" / "data" / "ai_hints.ini", "not needed");
        write_file(root / "content" / "tracks" / "magione" / "magione.kn5", "huge track");
    }

    const std::string kMagioneCfg = "[SERVER]\nNAME=Club\nCARS=abarth500\nTRACK=magione\nCONFIG_TRACK=\nWELCOME_MESSAGE=\n";
    const std::string kOneAbarth = "[CAR_0]\nMODEL=abarth500\nSKIN=red\n";
}

TEST_CASE("A Runtime Stage holds the rendered configuration with the CSP options in the Welcome Message", "[stage]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    auto config = preset(kMagioneCfg, kOneAbarth);
    config.welcome_message = "Welcome to the club";
    config.csp_extra_options = "[EXTRA_RULES]\nALLOW_WRONG_WAY=1\n";
    config.blacklist = "76561198000000001\n";
    config.cm_content = R"({"cars":{"abarth500":{"url":"https://example.com/a.zip"}},"track":{"id":"magione","url":"https://example.com/t.zip"}})";

    const auto plan = ac_srv::core::plan_runtime_stage(config, game_root.path());
    TempDir stage;
    ac_srv::core::write_stage_folder(plan, stage / "run");
    const auto root = stage / "run";

    // acServer only reads WELCOME_MESSAGE, relative to its working directory (the stage root).
    const auto server_cfg = read_file(root / "cfg" / "server_cfg.ini");
    CHECK(server_cfg.find("WELCOME_MESSAGE=welcome_message.txt\n") != std::string::npos);
    CHECK(server_cfg.find("TRACK=magione\n") != std::string::npos);
    const auto welcome = read_file(root / "welcome_message.txt");
    CHECK(welcome.starts_with("Welcome to the club" + std::string(32, '\t') + "$CSP0:"));

    CHECK(read_file(root / "cfg" / "entry_list.ini") == kOneAbarth);
    CHECK(read_file(root / "blacklist.txt") == "76561198000000001\n");
    const auto content = read_file(root / "cm_content" / "content.json");
    CHECK(content.find("https://example.com/t.zip") != std::string::npos);
    CHECK(content.find("\"id\"") == std::string::npos); // the app's own bookkeeping key is stripped
    CHECK(fs::is_directory(root / "results"));

    // The Game Root is never written.
    CHECK_FALSE(fs::exists(game_root / "server" / "cfg"));
}

TEST_CASE("Only CSP options still produce a Welcome Message file for CSP clients", "[stage]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    auto config = preset(kMagioneCfg, kOneAbarth);
    config.csp_extra_options = "[EXTRA_RULES]\nALLOW_WRONG_WAY=1\n";

    const auto plan = ac_srv::core::plan_runtime_stage(config, game_root.path());
    TempDir stage;
    ac_srv::core::write_stage_folder(plan, stage.path());

    CHECK(read_file(stage / "cfg" / "server_cfg.ini").find("WELCOME_MESSAGE=welcome_message.txt\n") != std::string::npos);
    CHECK(read_file(stage / "welcome_message.txt").starts_with(std::string(32, '\t') + "$CSP0:"));
    CHECK_FALSE(fs::exists(stage / "cm_content")); // no Mod Download Links offered
}

TEST_CASE("Without a Welcome Message the stage clears WELCOME_MESSAGE", "[stage]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    auto config = preset("[SERVER]\nCARS=abarth500\nTRACK=magione\nWELCOME_MESSAGE=C:\\old\\welcome.txt\n", kOneAbarth);

    const auto plan = ac_srv::core::plan_runtime_stage(config, game_root.path());
    TempDir stage;
    ac_srv::core::write_stage_folder(plan, stage.path());

    CHECK(read_file(stage / "cfg" / "server_cfg.ini").find("WELCOME_MESSAGE=\n") != std::string::npos);
    CHECK_FALSE(fs::exists(stage / "welcome_message.txt"));
    CHECK(read_file(stage / "blacklist.txt").empty());
}

TEST_CASE("A Runtime Stage extracts only the checksum files acServer verifies", "[stage]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    // An unpacked mod car that is only in the Entry List.
    add_car(game_root.path(), "mod_car");
    write_file(game_root / "content" / "cars" / "mod_car" / "data" / "engine.ini", "[ENGINE]\n");
    write_file(game_root / "content" / "cars" / "mod_car" / "data" / "sub" / "lut.lut", "1|2\n");
    write_file(game_root / "content" / "cars" / "mod_car" / "mod_car.kn5", "huge model");

    const auto config = preset(kMagioneCfg, kOneAbarth + "[CAR_1]\nMODEL=mod_car\n[CAR_2]\nMODEL=abarth500\n");
    const auto plan = ac_srv::core::plan_runtime_stage(config, game_root.path());
    CHECK(plan.gaps.empty());

    TempDir stage;
    ac_srv::core::write_stage_folder(plan, stage.path());
    CHECK(files_below(stage.path()) == std::set<std::string>{
                                           "blacklist.txt",
                                           "cfg/entry_list.ini",
                                           "cfg/server_cfg.ini",
                                           "content/cars/abarth500/data.acd",
                                           "content/cars/mod_car/data/engine.ini",
                                           "content/cars/mod_car/data/sub/lut.lut",
                                           "content/tracks/magione/data/drs_zones.ini",
                                           "content/tracks/magione/data/surfaces.ini",
                                           "content/tracks/magione/models.ini",
                                           "system/data/surfaces.ini",
                                       });
    CHECK(read_file(stage / "content" / "cars" / "abarth500" / "data.acd") == "ACD-abarth");
    CHECK(read_file(stage / "content" / "tracks" / "magione" / "data" / "surfaces.ini") == "[SURFACE_0]\nKEY=MAGIONE\n");
    CHECK(read_file(stage / "system" / "data" / "surfaces.ini") == "[SURFACE_0]\nKEY=ROAD\n");
}

TEST_CASE("A Track Layout stages its models_<layout>.ini and its own data folder", "[stage]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    add_track_layout(game_root.path(), "ks_drag", "drag200");
    add_track_layout(game_root.path(), "ks_drag", "drag400");
    for (const auto layout : {"drag200", "drag400"})
    {
        write_file(game_root / "content" / "tracks" / "ks_drag" / (std::string{"models_"} + layout + ".ini"), layout);
        write_file(game_root / "content" / "tracks" / "ks_drag" / layout / "data" / "surfaces.ini", layout);
    }

    const auto config = preset("[SERVER]\nCARS=abarth500\nTRACK=ks_drag\nCONFIG_TRACK=drag400\n", kOneAbarth);
    TempDir stage;
    ac_srv::core::write_stage_folder(ac_srv::core::plan_runtime_stage(config, game_root.path()), stage.path());

    CHECK(read_file(stage / "content" / "tracks" / "ks_drag" / "models_drag400.ini") == "drag400");
    CHECK(read_file(stage / "content" / "tracks" / "ks_drag" / "drag400" / "data" / "surfaces.ini") == "drag400");
    CHECK_FALSE(fs::exists(stage / "content" / "tracks" / "ks_drag" / "models_drag200.ini"));
    CHECK_FALSE(fs::exists(stage / "content" / "tracks" / "ks_drag" / "drag200"));
}

TEST_CASE("A CSP minimum-version TRACK stages the track where acServer resolves it on Windows and Linux", "[stage]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    const auto config = preset("[SERVER]\nCARS=abarth500\nTRACK=csp/2651/../H/../magione\n", kOneAbarth);

    TempDir stage;
    ac_srv::core::write_stage_folder(ac_srv::core::plan_runtime_stage(config, game_root.path()), stage.path());

    // "content/tracks/csp/2651/../H/../magione" is content/tracks/csp/magione; a Linux kernel
    // also needs the folders csp/2651 and csp/H to exist to walk the "..".
    CHECK(read_file(stage / "content" / "tracks" / "csp" / "magione" / "data" / "surfaces.ini") == "[SURFACE_0]\nKEY=MAGIONE\n");
    CHECK(fs::is_directory(stage / "content" / "tracks" / "csp" / "2651"));
    CHECK(fs::is_directory(stage / "content" / "tracks" / "csp" / "H"));
    CHECK(read_file(stage / "cfg" / "server_cfg.ini").find("TRACK=csp/2651/../H/../magione\n") != std::string::npos);
}

TEST_CASE("Checksum files the Game Root lacks are reported as stage gaps", "[stage]")
{
    TempDir game_root;
    make_game_root(game_root.path());
    add_car(game_root.path(), "no_data_car");
    add_track_layout(game_root.path(), "bare", "short");

    const auto config = preset("[SERVER]\nCARS=no_data_car;not_installed\nTRACK=bare\nCONFIG_TRACK=short\n");
    const auto plan = ac_srv::core::plan_runtime_stage(config, game_root.path());

    const auto cars = game_root / "content" / "cars";
    const auto track = game_root / "content" / "tracks" / "bare";
    CHECK(plan.gaps == std::vector<StageGap>{
                           {StageGapKind::CarData, "no_data_car", cars / "no_data_car" / "data.acd"},
                           {StageGapKind::CarData, "not_installed", cars / "not_installed" / "data.acd"},
                           {StageGapKind::TrackModels, "bare", track / "models_short.ini"},
                           {StageGapKind::TrackSurfaces, "bare", track / "short" / "data" / "surfaces.ini"},
                           {StageGapKind::SystemSurfaces, "", game_root / "system" / "data" / "surfaces.ini"},
                       });
}

TEST_CASE("A Windows Server Package folder bundles acServer.exe and a launch script", "[stage][package]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    const auto config = preset(kMagioneCfg, kOneAbarth);

    const auto plan = ac_srv::core::plan_server_package(config, game_root.path(), ServerPlatform::Windows);
    CHECK(plan.gaps.empty());
    TempDir out;
    const auto package = out / "Club-windows";
    ac_srv::core::write_stage_folder(plan, package);

    CHECK(read_file(package / "acServer.exe") == "MZ");
    CHECK_FALSE(fs::exists(package / "acServer"));
    const auto script = read_file(package / "start-server.bat");
    CHECK(script.find("cd /d \"%~dp0\"\r\n") != std::string::npos);
    CHECK(script.find("acServer.exe") != std::string::npos);
    CHECK(fs::exists(package / "cfg" / "server_cfg.ini"));
    CHECK(fs::exists(package / "content" / "cars" / "abarth500" / "data.acd"));
    CHECK(fs::is_directory(package / "results"));
}

TEST_CASE("A Linux Server Package ZIP keeps acServer and its launch script executable", "[stage][package]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    auto config = preset(kMagioneCfg, kOneAbarth);
    config.welcome_message = "Ciao \xC3\xA8 benvenuto";

    const auto plan = ac_srv::core::plan_server_package(config, game_root.path(), ServerPlatform::Linux);
    TempDir out;
    const auto zip_file = out / "Club-linux.zip";
    ac_srv::core::write_stage_zip(plan, zip_file);

    const auto entries = zip_reader::read(zip_file);
    std::set<std::string> names;
    for (const auto& [name, entry] : entries)
    {
        names.insert(name);
        CHECK(entry.utf8);
    }
    CHECK(names == std::set<std::string>{
                       "acServer",
                       "blacklist.txt",
                       "cfg/entry_list.ini",
                       "cfg/server_cfg.ini",
                       "content/cars/abarth500/data.acd",
                       "content/tracks/magione/data/drs_zones.ini",
                       "content/tracks/magione/data/surfaces.ini",
                       "content/tracks/magione/models.ini",
                       "results/",
                       "start-server.sh",
                       "system/data/surfaces.ini",
                       "welcome_message.txt",
                   });
    CHECK(entries.at("acServer").data == "\x7f" "ELF");
    CHECK(entries.at("acServer").unix_mode == 0100755);
    CHECK(entries.at("start-server.sh").unix_mode == 0100755);
    CHECK(entries.at("start-server.sh").data.starts_with("#!/bin/sh\n"));
    CHECK(entries.at("start-server.sh").data.find('\r') == std::string::npos);
    CHECK(entries.at("start-server.sh").data.find("./acServer") != std::string::npos);
    CHECK(entries.at("cfg/server_cfg.ini").unix_mode == 0100644);
    CHECK(entries.at("results/").directory);
    CHECK(entries.at("welcome_message.txt").data == "Ciao \xC3\xA8 benvenuto");
    CHECK(entries.at("content/cars/abarth500/data.acd").data == "ACD-abarth");
}

TEST_CASE("A Server Package ZIP includes an unpacked car data folder file by file", "[stage][package]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    add_car(game_root.path(), "mod_car");
    write_file(game_root / "content" / "cars" / "mod_car" / "data" / "engine.ini", "[ENGINE]\n");
    const auto config = preset("[SERVER]\nCARS=mod_car\nTRACK=magione\n", "[CAR_0]\nMODEL=mod_car\n");

    TempDir out;
    ac_srv::core::write_stage_zip(ac_srv::core::plan_server_package(config, game_root.path(), ServerPlatform::Windows),
                                  out / "pkg.zip");
    const auto entries = zip_reader::read(out / "pkg.zip");
    CHECK(entries.at("content/cars/mod_car/data/engine.ini").data == "[ENGINE]\n");
    CHECK(entries.contains("acServer.exe"));
    CHECK(entries.contains("start-server.bat"));
}

TEST_CASE("A Server Package reports a missing server binary and never overwrites a non-empty folder", "[stage][package]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    fs::remove(game_root / "server" / "acServer");
    const auto config = preset(kMagioneCfg, kOneAbarth);

    const auto plan = ac_srv::core::plan_server_package(config, game_root.path(), ServerPlatform::Linux);
    CHECK(plan.gaps == std::vector<StageGap>{{StageGapKind::ServerBinary, "", game_root / "server" / "acServer"}});

    TempDir out;
    write_file(out / "existing" / "keep.txt", "mine");
    CHECK_THROWS_AS(ac_srv::core::write_stage_folder(plan, out / "existing"), ac_srv::core::StageError);
    CHECK(read_file(out / "existing" / "keep.txt") == "mine");
    CHECK(files_below(out.path()) == std::set<std::string>{"existing/keep.txt"}); // no partial output left
}

TEST_CASE("Restaging a Runtime Stage replaces its files and keeps the results of earlier sessions", "[stage][runtime]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    TempDir presets;
    const auto stage = presets / "club" / "runtime";

    auto config = preset(kMagioneCfg, kOneAbarth);
    config.welcome_message = "First event";
    ac_srv::core::refresh_runtime_stage(ac_srv::core::plan_runtime_stage(config, game_root.path()), stage);
    CHECK(read_file(stage / "welcome_message.txt").starts_with("First event"));

    // acServer wrote a session result and the host left a stray file in the stage.
    write_file(stage / "results" / "2026_12_17_20_00_RACE.json", "{\"Type\":\"RACE\"}");
    write_file(stage / "stray.txt", "left over");

    config.welcome_message = {};
    config.blacklist = "76561198000000002\n";
    ac_srv::core::refresh_runtime_stage(ac_srv::core::plan_runtime_stage(config, game_root.path()), stage);

    CHECK(files_below(stage) == std::set<std::string>{
                                    "blacklist.txt",
                                    "cfg/entry_list.ini",
                                    "cfg/server_cfg.ini",
                                    "content/cars/abarth500/data.acd",
                                    "content/tracks/magione/data/drs_zones.ini",
                                    "content/tracks/magione/data/surfaces.ini",
                                    "content/tracks/magione/models.ini",
                                    "results/2026_12_17_20_00_RACE.json",
                                    "system/data/surfaces.ini",
                                });
    CHECK(read_file(stage / "blacklist.txt") == "76561198000000002\n");
    CHECK(read_file(stage / "results" / "2026_12_17_20_00_RACE.json") == "{\"Type\":\"RACE\"}");
    // Nothing is left beside the stage.
    std::set<std::string> siblings;
    for (const auto& entry : fs::directory_iterator(presets / "club"))
    {
        siblings.insert(entry.path().filename().string());
    }
    CHECK(siblings == std::set<std::string>{"runtime"});
}

TEST_CASE("A Runtime Stage carries the fixed setups its Entry Slots name from the Game Root server folder", "[stage]")
{
    TempDir game_root;
    make_basic_root(game_root.path());
    write_file(game_root / "server" / "setups" / "abarth500" / "league.ini", "[FRONT_WING]\nVALUE=3\n");
    const auto entry_list = kOneAbarth + "FIXED_SETUP=abarth500/league.ini\n"
                                         "[CAR_1]\nMODEL=abarth500\nSKIN=red\nFIXED_SETUP=abarth500/missing.ini\n"
                                         "[CAR_2]\nMODEL=abarth500\nSKIN=red\nFIXED_SETUP=../../system/data/surfaces.ini\n";

    const auto plan = ac_srv::core::plan_runtime_stage(preset(kMagioneCfg, entry_list), game_root.path());
    TempDir out;
    ac_srv::core::write_stage_folder(plan, out / "stage");

    CHECK(read_file(out / "stage" / "setups" / "abarth500" / "league.ini") == "[FRONT_WING]\nVALUE=3\n");
    CHECK_FALSE(fs::exists(out / "stage" / "setups" / "abarth500" / "missing.ini"));
    // A setup name never reaches outside the Game Root's server/setups folder.
    CHECK(files_below(out / "stage" / "setups") == std::set<std::string>{"abarth500/league.ini"});
}
