#pragma once

// Private: SQLite persistence of the Mod Library index. Each item is stored as a JSON
// document keyed by (kind, id) together with its file fingerprint.

#include "content_scanner.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct sqlite3;

namespace ac_srv::core::library::detail
{
    struct CachedItem
    {
        std::string fingerprint;
        std::string document; // JSON serialization of the item
    };

    using ItemKey = std::pair<ItemKind, std::string>;
    using CachedItems = std::map<ItemKey, CachedItem>;

    class LibraryCache
    {
    public:
        // Opens or creates the cache; a corrupt or incompatible cache file is recreated.
        // Throws std::runtime_error when no cache can be opened.
        explicit LibraryCache(const std::filesystem::path& file);
        ~LibraryCache();
        LibraryCache(const LibraryCache&) = delete;
        LibraryCache& operator=(const LibraryCache&) = delete;

        [[nodiscard]] std::optional<std::filesystem::path> game_root();
        [[nodiscard]] CachedItems load_items();

        // Applies one refresh in a single transaction. When replace_all is set every stored
        // item is discarded first and game_root is recorded.
        void store(const std::filesystem::path& game_root, bool replace_all, const CachedItems& upserts,
                   const std::vector<ItemKey>& removals);

    private:
        void open(const std::filesystem::path& file);
        void exec(const char* sql);

        sqlite3* m_db = nullptr;
    };
}
