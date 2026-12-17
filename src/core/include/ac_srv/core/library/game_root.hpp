#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <vector>

namespace ac_srv::core::library
{
    // What was found in a candidate Game Root folder.
    struct GameRootInspection
    {
        std::filesystem::path path;
        bool has_content_folders = false;   // content/cars and content/tracks
        bool has_server_executable = false; // server/acServer.exe
        std::size_t car_count = 0;
        std::size_t track_count = 0;

        // A usable Game Root has the content folders and the Windows server binary.
        [[nodiscard]] bool is_valid() const noexcept { return has_content_folders && has_server_executable; }
    };

    // Inspects any folder (which may not exist) as a potential Game Root.
    [[nodiscard]] GameRootInspection inspect_game_root(const std::filesystem::path& folder);

    // OS boundary: where Steam is installed. The production adapter reads the Windows
    // registry; tests provide fixed paths.
    class SteamLocator
    {
    public:
        virtual ~SteamLocator() = default;
        [[nodiscard]] virtual std::vector<std::filesystem::path> steam_install_paths() const = 0;
    };

    // Reads HKCU\Software\Valve\Steam\SteamPath and HKLM ...\Valve\Steam\InstallPath.
    [[nodiscard]] std::unique_ptr<SteamLocator> make_registry_steam_locator();

    // Finds Assetto Corsa installations in every Steam library folder (primary and
    // secondary drives, from steamapps/libraryfolders.vdf). Each existing installation
    // folder is returned once, valid or not, in library order.
    [[nodiscard]] std::vector<GameRootInspection> detect_game_roots(const SteamLocator& steam);
}
