#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ac_srv::core::library
{
    // A non-fatal problem met while indexing a metadata file (repaired JSON, missing or
    // unreadable file). The item is still part of the Mod Library.
    struct LibraryDiagnostic
    {
        std::filesystem::path file;
        std::string message;

        bool operator==(const LibraryDiagnostic&) const = default;
    };

    struct Skin
    {
        std::string id;          // folder under content/cars/<car>/skins/
        std::string name;        // ui_skin.json "skinname", or the id
        std::string driver_name; // ui_skin.json "drivername"
        std::string team;
        std::string number;
        std::filesystem::path preview; // preview.jpg, empty when absent

        bool operator==(const Skin&) const = default;
    };

    // One tyre compound of a Car, from its tyres.ini ([FRONT], [FRONT_1], ...).
    struct TyreCompound
    {
        std::string short_name; // SHORT_NAME, as used by server_cfg.ini LEGAL_TYRES
        std::string name;       // NAME, e.g. "Semislicks"

        bool operator==(const TyreCompound&) const = default;
    };

    struct Car
    {
        std::string id;   // folder under content/cars/
        std::string name; // ui_car.json "name", or the id
        std::string brand;
        std::string car_class;
        std::vector<std::string> tags;
        std::filesystem::path badge; // ui/badge.png, empty when absent
        bool has_data_acd = false;   // packed physics data (data.acd)
        bool has_data_folder = false; // unpacked physics data (data/)
        // In tyres.ini order, without duplicates. Read from data/ when present, otherwise
        // from data.acd; empty when neither can be read.
        std::vector<TyreCompound> tyre_compounds;
        std::vector<Skin> skins;     // ordered by id
        std::vector<LibraryDiagnostic> diagnostics;

        bool operator==(const Car&) const = default;
    };

    struct TrackLayout
    {
        std::string id;   // empty for the default layout, else the layout folder name
        std::string name; // ui_track.json "name", or the track id
        std::string length; // as written in ui_track.json (e.g. "5793" or "5.8 km")
        int pitboxes = 0;
        std::string country;
        std::filesystem::path preview; // empty when absent
        std::filesystem::path outline; // empty when absent

        bool operator==(const TrackLayout&) const = default;
    };

    struct Track
    {
        std::string id;   // folder under content/tracks/
        std::string name; // default layout name, else the first layout's name
        std::vector<TrackLayout> layouts; // default layout first, then by id
        std::vector<LibraryDiagnostic> diagnostics;

        bool operator==(const Track&) const = default;
    };

    struct WeatherProfile
    {
        std::string id;   // folder under content/weather/
        std::string name; // weather.ini [LAUNCHER] NAME, or the id
        std::vector<LibraryDiagnostic> diagnostics;

        bool operator==(const WeatherProfile&) const = default;
    };

    enum class RefreshMode
    {
        Incremental, // re-read only items whose files were added, changed or removed
        Full,        // discard the index and re-read every item
    };

    // What a Library Refresh changed. Counts cover Car, Track and Weather Profile items.
    struct RefreshSummary
    {
        std::size_t added = 0;
        std::size_t updated = 0;
        std::size_t removed = 0;
        std::size_t unchanged = 0;
        std::size_t scanned = 0; // items whose metadata files were read
    };

    // Called from scanner threads with the number of items scanned so far and the total to scan.
    using RefreshProgress = std::function<void(std::size_t scanned, std::size_t total)>;

    // The indexed catalog of the Game Root's content, persisted in a local SQLite cache so
    // later startups and incremental refreshes do not re-read unchanged mods.
    // Queries are thread-safe and may run while a refresh is in progress; they return the
    // last completed index.
    class ModLibrary
    {
    public:
        // Opens (or creates) the SQLite cache file. Throws std::runtime_error when the cache
        // cannot be opened.
        explicit ModLibrary(std::filesystem::path cache_file);
        ~ModLibrary();
        ModLibrary(const ModLibrary&) = delete;
        ModLibrary& operator=(const ModLibrary&) = delete;

        // Loads the cached index of game_root without touching the Game Root. Returns false
        // (and leaves the library empty) when the cache holds no index for that folder.
        bool load_cached(const std::filesystem::path& game_root);

        // Library Refresh: scans game_root (in parallel) and updates the index and the cache.
        // Switching to a different Game Root always re-reads everything.
        RefreshSummary refresh(const std::filesystem::path& game_root, RefreshMode mode,
                               const RefreshProgress& progress = {});

        // Runs refresh() on a background thread. Refreshes are serialized.
        [[nodiscard]] std::future<RefreshSummary> refresh_async(std::filesystem::path game_root, RefreshMode mode,
                                                                RefreshProgress progress = {});

        [[nodiscard]] std::optional<std::filesystem::path> game_root() const;
        [[nodiscard]] std::vector<Car> cars() const;               // ordered by id
        [[nodiscard]] std::vector<Track> tracks() const;           // ordered by id
        [[nodiscard]] std::vector<WeatherProfile> weather_profiles() const; // ordered by id
        [[nodiscard]] std::optional<Car> find_car(const std::string& id) const;
        [[nodiscard]] std::optional<Track> find_track(const std::string& id) const;
        // All item diagnostics of the current index.
        [[nodiscard]] std::vector<LibraryDiagnostic> diagnostics() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };
}
