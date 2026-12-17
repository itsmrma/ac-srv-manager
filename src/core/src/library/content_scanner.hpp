#pragma once

// Private: reads one Mod Library item from its content folder, and computes the cheap
// file fingerprint used to decide whether an item must be read again.

#include <ac_srv/core/library/mod_library.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace ac_srv::core::library::detail
{
    enum class ItemKind
    {
        Car = 0,
        Track = 1,
        Weather = 2,
    };

    inline constexpr ItemKind kAllItemKinds[] = {ItemKind::Car, ItemKind::Track, ItemKind::Weather};

    // content/cars, content/tracks or content/weather under the Game Root.
    [[nodiscard]] std::filesystem::path content_folder(const std::filesystem::path& game_root, ItemKind kind);

    // Folder ids of the items of one kind, as found on disk.
    [[nodiscard]] std::vector<std::string> list_item_ids(const std::filesystem::path& game_root, ItemKind kind);

    // Hash of the names, sizes and write times of the files an item is read from.
    [[nodiscard]] std::string fingerprint_item(const std::filesystem::path& game_root, ItemKind kind, const std::string& id);

    [[nodiscard]] Car scan_car(const std::filesystem::path& game_root, const std::string& id);
    [[nodiscard]] Track scan_track(const std::filesystem::path& game_root, const std::string& id);
    [[nodiscard]] WeatherProfile scan_weather(const std::filesystem::path& game_root, const std::string& id);
}
