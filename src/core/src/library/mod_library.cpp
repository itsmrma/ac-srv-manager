#include <ac_srv/core/library/mod_library.hpp>

#include "content_scanner.hpp"
#include "library_cache.hpp"
#include "library_io.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cwctype>
#include <exception>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <variant>

namespace ac_srv::core::library
{
    namespace fs = std::filesystem;
    using detail::ItemKey;
    using detail::ItemKind;

    namespace
    {
        using json = nlohmann::json;

        // ---- JSON documents stored in the cache -------------------------------------------

        json path_json(const fs::path& p) { return detail::to_utf8(p); }
        fs::path json_path(const json& j) { return detail::from_utf8(j.get<std::string>()); }

        json diagnostics_json(const std::vector<LibraryDiagnostic>& diagnostics)
        {
            json array = json::array();
            for (const auto& d : diagnostics) array.push_back({{"file", path_json(d.file)}, {"message", d.message}});
            return array;
        }

        std::vector<LibraryDiagnostic> json_diagnostics(const json& array)
        {
            std::vector<LibraryDiagnostic> diagnostics;
            for (const auto& d : array) diagnostics.push_back({json_path(d.at("file")), d.at("message").get<std::string>()});
            return diagnostics;
        }

        json to_document(const Car& car)
        {
            json skins = json::array();
            for (const auto& s : car.skins)
            {
                skins.push_back({{"id", s.id}, {"name", s.name}, {"driver_name", s.driver_name}, {"team", s.team},
                                 {"number", s.number}, {"preview", path_json(s.preview)}});
            }
            json compounds = json::array();
            for (const auto& c : car.tyre_compounds) compounds.push_back({{"short_name", c.short_name}, {"name", c.name}});
            return {{"id", car.id}, {"name", car.name}, {"brand", car.brand}, {"class", car.car_class},
                    {"tags", car.tags}, {"badge", path_json(car.badge)}, {"data_acd", car.has_data_acd},
                    {"data_folder", car.has_data_folder}, {"tyres", std::move(compounds)}, {"skins", std::move(skins)},
                    {"diagnostics", diagnostics_json(car.diagnostics)}};
        }

        Car car_from(const json& j)
        {
            Car car;
            car.id = j.at("id").get<std::string>();
            car.name = j.at("name").get<std::string>();
            car.brand = j.at("brand").get<std::string>();
            car.car_class = j.at("class").get<std::string>();
            car.tags = j.at("tags").get<std::vector<std::string>>();
            car.badge = json_path(j.at("badge"));
            car.has_data_acd = j.at("data_acd").get<bool>();
            car.has_data_folder = j.at("data_folder").get<bool>();
            for (const auto& c : j.at("tyres"))
            {
                car.tyre_compounds.push_back({c.at("short_name").get<std::string>(), c.at("name").get<std::string>()});
            }
            for (const auto& s : j.at("skins"))
            {
                car.skins.push_back(Skin{s.at("id").get<std::string>(), s.at("name").get<std::string>(),
                                         s.at("driver_name").get<std::string>(), s.at("team").get<std::string>(),
                                         s.at("number").get<std::string>(), json_path(s.at("preview"))});
            }
            car.diagnostics = json_diagnostics(j.at("diagnostics"));
            return car;
        }

        json to_document(const Track& track)
        {
            json layouts = json::array();
            for (const auto& l : track.layouts)
            {
                layouts.push_back({{"id", l.id}, {"name", l.name}, {"length", l.length}, {"pitboxes", l.pitboxes},
                                   {"country", l.country}, {"preview", path_json(l.preview)},
                                   {"outline", path_json(l.outline)}});
            }
            return {{"id", track.id}, {"name", track.name}, {"layouts", std::move(layouts)},
                    {"diagnostics", diagnostics_json(track.diagnostics)}};
        }

        Track track_from(const json& j)
        {
            Track track;
            track.id = j.at("id").get<std::string>();
            track.name = j.at("name").get<std::string>();
            for (const auto& l : j.at("layouts"))
            {
                track.layouts.push_back(TrackLayout{l.at("id").get<std::string>(), l.at("name").get<std::string>(),
                                                    l.at("length").get<std::string>(), l.at("pitboxes").get<int>(),
                                                    l.at("country").get<std::string>(), json_path(l.at("preview")),
                                                    json_path(l.at("outline"))});
            }
            track.diagnostics = json_diagnostics(j.at("diagnostics"));
            return track;
        }

        json to_document(const WeatherProfile& weather)
        {
            return {{"id", weather.id}, {"name", weather.name}, {"diagnostics", diagnostics_json(weather.diagnostics)}};
        }

        WeatherProfile weather_from(const json& j)
        {
            return WeatherProfile{j.at("id").get<std::string>(), j.at("name").get<std::string>(),
                                  json_diagnostics(j.at("diagnostics"))};
        }

        std::string dump(const json& document)
        {
            // Metadata text may still hold invalid UTF-8 (e.g. weather.ini): replace, never throw.
            return document.dump(-1, ' ', false, json::error_handler_t::replace);
        }

        // Case-insensitive identity of a folder, for comparing Game Roots.
        std::wstring folder_identity(const fs::path& p)
        {
            std::error_code ec;
            auto normal = fs::weakly_canonical(p, ec);
            if (ec) normal = p.lexically_normal();
            auto text = normal.make_preferred().wstring();
            while (text.size() > 3 && text.back() == L'\\') text.pop_back();
            std::ranges::transform(text, text.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
            return text;
        }

        bool same_folder(const fs::path& a, const fs::path& b)
        {
            return folder_identity(a) == folder_identity(b);
        }

        using ScannedItem = std::variant<Car, Track, WeatherProfile>;

        ScannedItem scan_item(const fs::path& root, ItemKind kind, const std::string& id)
        {
            try
            {
                switch (kind)
                {
                case ItemKind::Car: return detail::scan_car(root, id);
                case ItemKind::Track: return detail::scan_track(root, id);
                case ItemKind::Weather: return detail::scan_weather(root, id);
                }
            }
            catch (const std::exception& e)
            {
                // Never drop a mod: index it under its folder name with the error attached.
                const LibraryDiagnostic diagnostic{detail::content_folder(root, kind) / detail::from_utf8(id),
                                                   std::string{"could not be read: "} + e.what()};
                switch (kind)
                {
                case ItemKind::Car: return Car{.id = id, .name = id, .diagnostics = {diagnostic}};
                case ItemKind::Track:
                    return Track{.id = id, .name = id, .layouts = {TrackLayout{.name = id}}, .diagnostics = {diagnostic}};
                case ItemKind::Weather: return WeatherProfile{id, id, {diagnostic}};
                }
            }
            return WeatherProfile{id, id, {}};
        }

        // Reads the given items on a pool of worker threads.
        std::vector<ScannedItem> scan_parallel(const fs::path& root, const std::vector<std::pair<ItemKey, std::string>>& jobs,
                                               const RefreshProgress& progress)
        {
            std::vector<std::optional<ScannedItem>> results(jobs.size());
            std::atomic<std::size_t> next{0};
            std::atomic<std::size_t> done{0};
            std::mutex progress_mutex;
            if (progress) progress(0, jobs.size());

            auto worker = [&] {
                for (std::size_t i = next++; i < jobs.size(); i = next++)
                {
                    const auto& [key, fingerprint] = jobs[i];
                    results[i] = scan_item(root, key.first, key.second);
                    const auto finished = ++done;
                    if (progress)
                    {
                        std::scoped_lock lock{progress_mutex};
                        progress(finished, jobs.size());
                    }
                }
            };

            const auto hardware = std::max(1u, std::thread::hardware_concurrency());
            const auto thread_count = std::min<std::size_t>(hardware, jobs.size() / 4 + 1);
            {
                std::vector<std::jthread> threads;
                for (std::size_t t = 1; t < thread_count; ++t) threads.emplace_back(worker);
                worker();
            }

            std::vector<ScannedItem> items;
            items.reserve(results.size());
            for (auto& r : results) items.push_back(std::move(*r));
            return items;
        }

        template <typename Item>
        std::vector<Item> values(const std::map<std::string, Item>& items)
        {
            std::vector<Item> result;
            result.reserve(items.size());
            for (const auto& [id, item] : items) result.push_back(item);
            return result;
        }
    }

    struct ModLibrary::Impl
    {
        // Index of one Game Root, replaced as a whole under data_mutex.
        struct Index
        {
            std::optional<fs::path> root;
            std::map<std::string, Car> cars;
            std::map<std::string, Track> tracks;
            std::map<std::string, WeatherProfile> weather;
            std::map<ItemKey, std::string> fingerprints;

            std::size_t size() const { return fingerprints.size(); }

            void put(const ItemKey& key, ScannedItem item)
            {
                std::visit(
                    [&](auto&& value) {
                        using T = std::decay_t<decltype(value)>;
                        if constexpr (std::is_same_v<T, Car>) cars.insert_or_assign(key.second, std::move(value));
                        else if constexpr (std::is_same_v<T, Track>) tracks.insert_or_assign(key.second, std::move(value));
                        else weather.insert_or_assign(key.second, std::move(value));
                    },
                    std::move(item));
            }

            void erase(const ItemKey& key)
            {
                fingerprints.erase(key);
                switch (key.first)
                {
                case ItemKind::Car: cars.erase(key.second); break;
                case ItemKind::Track: tracks.erase(key.second); break;
                case ItemKind::Weather: weather.erase(key.second); break;
                }
            }
        };

        explicit Impl(const fs::path& cache_file) : cache{cache_file} {}

        std::mutex refresh_mutex; // serializes refreshes and cache access
        detail::LibraryCache cache;

        mutable std::mutex data_mutex;
        Index index;

        Index snapshot() const
        {
            std::scoped_lock lock{data_mutex};
            return index;
        }

        void publish(Index next)
        {
            std::scoped_lock lock{data_mutex};
            index = std::move(next);
        }
    };

    ModLibrary::ModLibrary(fs::path cache_file) : m_impl{std::make_unique<Impl>(cache_file)} {}

    ModLibrary::~ModLibrary() = default;

    bool ModLibrary::load_cached(const fs::path& game_root)
    {
        std::scoped_lock refresh_lock{m_impl->refresh_mutex};
        const auto cached_root = m_impl->cache.game_root();
        if (!cached_root || !same_folder(*cached_root, game_root))
        {
            m_impl->publish({});
            return false;
        }

        Impl::Index next;
        next.root = game_root;
        try
        {
            for (auto& [key, item] : m_impl->cache.load_items())
            {
                const auto document = json::parse(item.document);
                switch (key.first)
                {
                case ItemKind::Car: next.put(key, car_from(document)); break;
                case ItemKind::Track: next.put(key, track_from(document)); break;
                case ItemKind::Weather: next.put(key, weather_from(document)); break;
                }
                next.fingerprints.emplace(key, std::move(item.fingerprint));
            }
        }
        catch (const std::exception&)
        {
            // Unusable cache content: behave as if nothing was cached; the next refresh rebuilds it.
            m_impl->publish({});
            return false;
        }
        m_impl->publish(std::move(next));
        return true;
    }

    RefreshSummary ModLibrary::refresh(const fs::path& game_root, RefreshMode mode, const RefreshProgress& progress)
    {
        std::scoped_lock refresh_lock{m_impl->refresh_mutex};
        const auto previous = m_impl->snapshot();
        const bool root_changed = !previous.root || !same_folder(*previous.root, game_root);
        const bool rescan_all = mode == RefreshMode::Full || root_changed;

        RefreshSummary summary;
        std::vector<std::pair<ItemKey, std::string>> jobs; // item and its current fingerprint
        std::set<ItemKey> present;
        for (const auto kind : detail::kAllItemKinds)
        {
            for (auto& id : detail::list_item_ids(game_root, kind))
            {
                ItemKey key{kind, std::move(id)};
                auto fingerprint = detail::fingerprint_item(game_root, kind, key.second);
                const auto known = previous.fingerprints.find(key);
                present.insert(key);
                if (!rescan_all && known != previous.fingerprints.end() && known->second == fingerprint)
                {
                    ++summary.unchanged;
                    continue;
                }
                jobs.emplace_back(std::move(key), std::move(fingerprint));
            }
        }

        auto scanned = scan_parallel(game_root, jobs, progress);
        summary.scanned = jobs.size();

        Impl::Index next = root_changed ? Impl::Index{} : previous;
        next.root = game_root;
        detail::CachedItems upserts;
        for (std::size_t i = 0; i < jobs.size(); ++i)
        {
            const auto& [key, fingerprint] = jobs[i];
            const bool existed = !root_changed && previous.fingerprints.contains(key);
            ++(existed ? summary.updated : summary.added);
            upserts.emplace(key, detail::CachedItem{fingerprint, std::visit([](const auto& item) { return dump(to_document(item)); }, scanned[i])});
            next.put(key, std::move(scanned[i]));
            next.fingerprints.insert_or_assign(key, fingerprint);
        }

        std::vector<ItemKey> removals;
        for (const auto& [key, fingerprint] : previous.fingerprints)
        {
            if (root_changed || !present.contains(key))
            {
                ++summary.removed;
                removals.push_back(key);
                if (!root_changed) next.erase(key);
            }
        }

        m_impl->cache.store(game_root, rescan_all, upserts, removals);
        m_impl->publish(std::move(next));
        return summary;
    }

    std::future<RefreshSummary> ModLibrary::refresh_async(fs::path game_root, RefreshMode mode, RefreshProgress progress)
    {
        return std::async(std::launch::async, [this, root = std::move(game_root), mode, progress = std::move(progress)] {
            return refresh(root, mode, progress);
        });
    }

    std::optional<fs::path> ModLibrary::game_root() const
    {
        std::scoped_lock lock{m_impl->data_mutex};
        return m_impl->index.root;
    }

    std::vector<Car> ModLibrary::cars() const
    {
        std::scoped_lock lock{m_impl->data_mutex};
        return values(m_impl->index.cars);
    }

    std::vector<Track> ModLibrary::tracks() const
    {
        std::scoped_lock lock{m_impl->data_mutex};
        return values(m_impl->index.tracks);
    }

    std::vector<WeatherProfile> ModLibrary::weather_profiles() const
    {
        std::scoped_lock lock{m_impl->data_mutex};
        return values(m_impl->index.weather);
    }

    std::optional<Car> ModLibrary::find_car(const std::string& id) const
    {
        std::scoped_lock lock{m_impl->data_mutex};
        const auto it = m_impl->index.cars.find(id);
        return it == m_impl->index.cars.end() ? std::nullopt : std::optional<Car>{it->second};
    }

    std::optional<Track> ModLibrary::find_track(const std::string& id) const
    {
        std::scoped_lock lock{m_impl->data_mutex};
        const auto it = m_impl->index.tracks.find(id);
        return it == m_impl->index.tracks.end() ? std::nullopt : std::optional<Track>{it->second};
    }

    std::vector<LibraryDiagnostic> ModLibrary::diagnostics() const
    {
        std::scoped_lock lock{m_impl->data_mutex};
        std::vector<LibraryDiagnostic> all;
        auto collect = [&](const auto& items) {
            for (const auto& [id, item] : items) all.insert(all.end(), item.diagnostics.begin(), item.diagnostics.end());
        };
        collect(m_impl->index.cars);
        collect(m_impl->index.tracks);
        collect(m_impl->index.weather);
        return all;
    }
}
