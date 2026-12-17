// Opt-in smoke checks against a real Assetto Corsa installation. Hidden from the default
// run; execute with:  ac_srv_core_tests.exe "[smoke]"
// The Game Root comes from AC_SRV_SMOKE_GAME_ROOT or else from Steam auto-detection.
#include "library_fixtures.hpp"

#include <ac_srv/core/library/game_root.hpp>
#include <ac_srv/core/library/mod_library.hpp>

#include <chrono>
#include <windows.h>
#include <iostream>

using namespace ac_srv::core::library;
using namespace library_fixtures;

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
