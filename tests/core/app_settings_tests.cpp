// Application preferences outside any Server Preset (the close-to-tray choice), persisted in a
// JSON file in a real temporary directory.
#include <catch_amalgamated.hpp>

#include "library_fixtures.hpp"

#include <ac_srv/core/app_settings.hpp>

#include <fstream>
#include <sstream>

using namespace library_fixtures;
using ac_srv::core::AppSettings;
using ac_srv::core::CloseAction;

TEST_CASE("Closing the window asks what to do until the user remembers a choice", "[settings]")
{
    TempDir dir;
    const auto file = dir / "settings" / "app_settings.json";
    CHECK(ac_srv::core::load_app_settings(file).close_action == CloseAction::Ask);

    ac_srv::core::save_app_settings(file, {CloseAction::MinimizeToTray});
    CHECK(ac_srv::core::load_app_settings(file).close_action == CloseAction::MinimizeToTray);

    ac_srv::core::save_app_settings(file, {CloseAction::StopServersAndExit});
    CHECK(ac_srv::core::load_app_settings(file).close_action == CloseAction::StopServersAndExit);

    ac_srv::core::save_app_settings(file, {CloseAction::Ask});
    CHECK(ac_srv::core::load_app_settings(file) == AppSettings{});
}

TEST_CASE("App settings tolerate damaged files and keep keys they do not know", "[settings]")
{
    TempDir dir;
    const auto file = dir / "app_settings.json";

    write_file(file, "{ not json");
    CHECK(ac_srv::core::load_app_settings(file) == AppSettings{});

    write_file(file, R"({"close_action":"explode","theme":"dark"})");
    CHECK(ac_srv::core::load_app_settings(file) == AppSettings{});

    ac_srv::core::save_app_settings(file, {CloseAction::MinimizeToTray});
    std::ifstream in{file, std::ios::binary};
    std::ostringstream text;
    text << in.rdbuf();
    CHECK(text.str().find("\"theme\": \"dark\"") != std::string::npos);
    CHECK(text.str().find("\"close_action\": \"minimize_to_tray\"") != std::string::npos);
}
