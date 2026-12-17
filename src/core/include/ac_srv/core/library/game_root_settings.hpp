#pragma once

#include <filesystem>
#include <optional>

namespace ac_srv::core::library
{
    // Persistence of the user's chosen Game Root in a small JSON settings file
    // (e.g. %LocalAppData%\ac-srv-manager\library_settings.json).

    // The saved Game Root, or nothing when none was saved or the file is unreadable.
    [[nodiscard]] std::optional<std::filesystem::path> load_saved_game_root(const std::filesystem::path& settings_file);

    // Atomically replaces the saved Game Root, creating the settings folder when needed.
    // Throws std::filesystem::filesystem_error when the file cannot be written.
    void save_game_root(const std::filesystem::path& settings_file, const std::filesystem::path& game_root);

    // True when the first-run setup wizard must be shown: no Game Root was saved, or the
    // saved folder is no longer a valid Game Root (moved, uninstalled, missing acServer.exe).
    [[nodiscard]] bool game_root_setup_required(const std::filesystem::path& settings_file);
}
