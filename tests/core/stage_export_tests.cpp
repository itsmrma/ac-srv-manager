// Stage & Export pipeline: Runtime Stages and Windows/Linux Server Packages built from a Server
// Preset and a fixture Game Root in real temporary directories.
#include <catch_amalgamated.hpp>

#include "library_fixtures.hpp"
#include "zip_reader.hpp"

#include <ac_srv/core/stage_export.hpp>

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
