#pragma once

#include <filesystem>

namespace ac_srv::core
{
    // What closing the main window does while Server Instances are running.
    enum class CloseAction
    {
        Ask,                // prompt: Minimize to Tray, Stop Servers & Exit, or Cancel
        MinimizeToTray,     // keep the servers running behind the System Tray icon
        StopServersAndExit, // stop every Server Instance, then exit
    };

    // Application preferences that are not part of a Server Preset, kept in a small JSON file
    // (e.g. %LocalAppData%\ac-srv-manager\app_settings.json). Unknown keys are preserved.
    struct AppSettings
    {
        CloseAction close_action = CloseAction::Ask;

        friend bool operator==(const AppSettings&, const AppSettings&) = default;
    };

    // The saved settings; defaults when the file is missing, unreadable or holds unknown values.
    [[nodiscard]] AppSettings load_app_settings(const std::filesystem::path& file);

    // Atomically replaces the saved settings, creating the folder when needed.
    // Throws std::filesystem::filesystem_error when the file cannot be written.
    void save_app_settings(const std::filesystem::path& file, const AppSettings& settings);
}
