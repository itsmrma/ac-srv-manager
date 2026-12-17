// Opt-in smoke checks against a real Assetto Corsa installation. Hidden from the default
// run; execute with:  ac_srv_core_tests.exe "[smoke]"
// The Game Root comes from AC_SRV_SMOKE_GAME_ROOT or else from Steam auto-detection.
#include "library_fixtures.hpp"

#include <ac_srv/core/library/game_root.hpp>
#include <ac_srv/core/library/mod_library.hpp>
#include <ac_srv/core/preflight.hpp>
#include <ac_srv/core/preset_import.hpp>
#include <ac_srv/core/stage_export.hpp>

#include "zip_reader.hpp"

#include <chrono>
#include <windows.h>
#include <iostream>

using namespace ac_srv::core::library;
using namespace library_fixtures;

namespace
{
    std::optional<fs::path> smoke_game_root()
    {
        if (wchar_t env[1024]{}; ::GetEnvironmentVariableW(L"AC_SRV_SMOKE_GAME_ROOT", env, 1024) > 0)
        {
            return fs::path{env};
        }
        const auto locator = make_registry_steam_locator();
        for (const auto& found : detect_game_roots(*locator))
        {
            if (found.is_valid()) return found.path;
        }
        return std::nullopt;
    }
}

TEST_CASE("Real installation: import the Kunos server preset, check it and export Server Packages", "[.][smoke]")
{
    const auto root = smoke_game_root();
    if (!root) SKIP("no Assetto Corsa installation found");
    const auto presets = ac_srv::core::find_content_manager_presets(*root);
    if (presets.empty()) SKIP("no server presets in server/presets");

    const auto imported = ac_srv::core::import_content_manager_preset(presets.front().folder);
    std::cout << "imported: " << imported.name << " from " << presets.front().folder.string() << "\n";

    TempDir tmp;
    ModLibrary library{tmp / "library.sqlite3"};
    library.refresh(*root, RefreshMode::Incremental);
    const auto cars = library.cars();
    const auto tracks = library.tracks();
    ac_srv::core::PreflightContext context;
    context.target = ac_srv::core::PreflightTarget::ExportLinux;
    context.game_root = *root;
    context.cars = cars;
    context.tracks = tracks;
    const auto report = ac_srv::core::run_preflight(imported.config, context);
    for (const auto& issue : report.issues)
    {
        std::cout << "  preflight " << (issue.severity == ac_srv::core::PreflightSeverity::Error ? "error " : "warning ")
                  << ac_srv::core::preflight_message_key(issue.rule);
        for (const auto& arg : issue.args) std::cout << " [" << arg << "]";
        std::cout << "\n";
    }

    for (const auto platform : {ac_srv::core::ServerPlatform::Windows, ac_srv::core::ServerPlatform::Linux})
    {
        const auto plan = ac_srv::core::plan_server_package(imported.config, *root, platform);
        CHECK(plan.gaps.empty());
        const auto zip = tmp / (platform == ac_srv::core::ServerPlatform::Linux ? "linux.zip" : "windows.zip");
        ac_srv::core::write_stage_zip(plan, zip);
        const auto entries = zip_reader::read(zip);
        std::cout << zip.filename().string() << ": " << entries.size() << " entries, " << fs::file_size(zip) << " bytes\n";
        CHECK(entries.contains(platform == ac_srv::core::ServerPlatform::Linux ? "acServer" : "acServer.exe"));
        CHECK(entries.contains("system/data/surfaces.ini"));
        ac_srv::core::write_stage_folder(plan, tmp / (platform == ac_srv::core::ServerPlatform::Linux ? "linux" : "windows"));
    }

    // Keep a Windows package for a manual acServer.exe run when AC_SRV_SMOKE_PACKAGE_DIR names a new folder.
    if (wchar_t out[1024]{}; ::GetEnvironmentVariableW(L"AC_SRV_SMOKE_PACKAGE_DIR", out, 1024) > 0)
    {
        ac_srv::core::write_stage_folder(ac_srv::core::plan_server_package(imported.config, *root, ac_srv::core::ServerPlatform::Windows),
                                         fs::path{out});
        std::cout << "package written to " << fs::path{out}.string() << "\n";
    }
}

TEST_CASE("Real installation: detection and a full Library Refresh", "[.][smoke]")
{
    std::optional<fs::path> root;
    if (wchar_t env[1024]{}; ::GetEnvironmentVariableW(L"AC_SRV_SMOKE_GAME_ROOT", env, 1024) > 0)
    {
        root = fs::path{env};
    }
    else
    {
        const auto locator = make_registry_steam_locator();
        for (const auto& found : detect_game_roots(*locator))
        {
            std::cout << "detected: " << found.path.string() << " cars=" << found.car_count
                      << " tracks=" << found.track_count << " acServer.exe=" << found.has_server_executable << "\n";
            if (!root && found.is_valid()) root = found.path;
        }
    }
    if (!root) SKIP("no Assetto Corsa installation found");

    const auto inspection = inspect_game_root(*root);
    REQUIRE(inspection.is_valid());

    TempDir tmp;
    ModLibrary library{tmp / "library.sqlite3"};
    const auto start = std::chrono::steady_clock::now();
    const auto full = library.refresh(*root, RefreshMode::Full);
    const auto scanned_at = std::chrono::steady_clock::now();
    const auto incremental = library.refresh(*root, RefreshMode::Incremental);
    const auto done_at = std::chrono::steady_clock::now();

    using ms = std::chrono::milliseconds;
    std::cout << "full: " << full.scanned << " items in " << std::chrono::duration_cast<ms>(scanned_at - start).count()
              << " ms; incremental: " << incremental.unchanged << " unchanged in "
              << std::chrono::duration_cast<ms>(done_at - scanned_at).count() << " ms; diagnostics: "
              << library.diagnostics().size() << "\n";
    for (const auto& d : library.diagnostics())
    {
        std::cout << "  " << d.file.string() << ": " << d.message << "\n";
    }

    CHECK(library.cars().size() == inspection.car_count);
    CHECK(library.tracks().size() == inspection.track_count);
    CHECK(incremental.scanned == 0);
}
