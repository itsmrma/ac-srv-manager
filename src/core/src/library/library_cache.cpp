#include "library_cache.hpp"

#include "library_io.hpp"

#include <sqlite3.h>

#include <stdexcept>
#include <system_error>

namespace ac_srv::core::library::detail
{
    namespace fs = std::filesystem;

    namespace
    {
        // Bump when the stored item documents change shape: older caches are discarded.
        constexpr const char* kSchemaVersion = "1";

        class Statement
        {
        public:
            Statement(sqlite3* db, const char* sql)
            {
                if (sqlite3_prepare_v2(db, sql, -1, &m_stmt, nullptr) != SQLITE_OK)
                {
                    throw std::runtime_error{std::string{"library cache: "} + sqlite3_errmsg(db)};
                }
            }
            ~Statement() { sqlite3_finalize(m_stmt); }
            Statement(const Statement&) = delete;
            Statement& operator=(const Statement&) = delete;

            Statement& bind(int index, std::string_view text)
            {
                sqlite3_bind_text(m_stmt, index, text.data(), static_cast<int>(text.size()), SQLITE_TRANSIENT);
                return *this;
            }
            Statement& bind(int index, int value)
            {
                sqlite3_bind_int(m_stmt, index, value);
                return *this;
            }

            // True while a row is available.
            bool step()
            {
                const int rc = sqlite3_step(m_stmt);
                if (rc == SQLITE_ROW) return true;
                if (rc != SQLITE_DONE)
                {
                    throw std::runtime_error{std::string{"library cache: "} + sqlite3_errmsg(sqlite3_db_handle(m_stmt))};
                }
                return false;
            }

            void run()
            {
                step();
                sqlite3_reset(m_stmt);
                sqlite3_clear_bindings(m_stmt);
            }

            std::string text(int column) const
            {
                const auto* value = reinterpret_cast<const char*>(sqlite3_column_text(m_stmt, column));
                return value ? std::string{value, static_cast<std::size_t>(sqlite3_column_bytes(m_stmt, column))} : std::string{};
            }
            int integer(int column) const { return sqlite3_column_int(m_stmt, column); }

        private:
            sqlite3_stmt* m_stmt = nullptr;
        };
    }

    LibraryCache::LibraryCache(const fs::path& file)
    {
        try
        {
            open(file);
        }
        catch (const std::exception&)
        {
            // Unreadable or corrupt cache: it only holds derived data, so start over.
            sqlite3_close(m_db);
            m_db = nullptr;
            std::error_code ec;
            for (const auto* suffix : {"", "-wal", "-shm"})
            {
                auto sibling = file;
                sibling += suffix;
                fs::remove(sibling, ec);
            }
            open(file);
        }
    }

    LibraryCache::~LibraryCache()
    {
        sqlite3_close(m_db);
    }

    void LibraryCache::open(const fs::path& file)
    {
        if (file.has_parent_path())
        {
            std::error_code ec;
            fs::create_directories(file.parent_path(), ec);
        }
        const auto utf8 = to_utf8(file);
        if (sqlite3_open_v2(utf8.c_str(), &m_db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK)
        {
            throw std::runtime_error{"library cache: cannot open " + utf8};
        }
        sqlite3_busy_timeout(m_db, 5000);
        exec("PRAGMA journal_mode=WAL");
        exec("PRAGMA synchronous=NORMAL");
        exec("CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT NOT NULL)");
        exec("CREATE TABLE IF NOT EXISTS items(kind INTEGER NOT NULL, id TEXT NOT NULL, fingerprint TEXT NOT NULL,"
             " document TEXT NOT NULL, PRIMARY KEY(kind, id))");

        std::string version;
        {
            Statement select{m_db, "SELECT value FROM meta WHERE key = 'schema_version'"};
            if (select.step()) version = select.text(0);
        }
        if (version != kSchemaVersion)
        {
            exec("BEGIN");
            exec("DELETE FROM items");
            exec("DELETE FROM meta");
            Statement{m_db, "INSERT INTO meta(key, value) VALUES('schema_version', ?)"}.bind(1, kSchemaVersion).run();
            exec("COMMIT");
        }
    }

    void LibraryCache::exec(const char* sql)
    {
        char* error = nullptr;
        if (sqlite3_exec(m_db, sql, nullptr, nullptr, &error) != SQLITE_OK)
        {
            std::string message = std::string{"library cache: "} + (error ? error : "error");
            sqlite3_free(error);
            throw std::runtime_error{message};
        }
    }

    std::optional<fs::path> LibraryCache::game_root()
    {
        Statement select{m_db, "SELECT value FROM meta WHERE key = 'game_root'"};
        if (!select.step()) return std::nullopt;
        return from_utf8(select.text(0));
    }

    CachedItems LibraryCache::load_items()
    {
        CachedItems items;
        Statement select{m_db, "SELECT kind, id, fingerprint, document FROM items"};
        while (select.step())
        {
            items.emplace(ItemKey{static_cast<ItemKind>(select.integer(0)), select.text(1)},
                          CachedItem{select.text(2), select.text(3)});
        }
        return items;
    }

    void LibraryCache::store(const fs::path& game_root, bool replace_all, const CachedItems& upserts,
                             const std::vector<ItemKey>& removals)
    {
        exec("BEGIN IMMEDIATE");
        try
        {
            if (replace_all)
            {
                exec("DELETE FROM items");
                Statement{m_db, "INSERT OR REPLACE INTO meta(key, value) VALUES('game_root', ?)"}.bind(1, to_utf8(game_root)).run();
            }
            Statement upsert{m_db, "INSERT OR REPLACE INTO items(kind, id, fingerprint, document) VALUES(?, ?, ?, ?)"};
            for (const auto& [key, item] : upserts)
            {
                upsert.bind(1, static_cast<int>(key.first)).bind(2, key.second).bind(3, item.fingerprint).bind(4, item.document).run();
            }
            Statement remove{m_db, "DELETE FROM items WHERE kind = ? AND id = ?"};
            for (const auto& key : removals)
            {
                remove.bind(1, static_cast<int>(key.first)).bind(2, key.second).run();
            }
            exec("COMMIT");
        }
        catch (...)
        {
            sqlite3_exec(m_db, "ROLLBACK", nullptr, nullptr, nullptr);
            throw;
        }
    }
}
