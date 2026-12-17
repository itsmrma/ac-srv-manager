#include "content_scanner.hpp"

#include "car_data.hpp"
#include "library_io.hpp"

#include <ac_srv/core/library/tolerant_json.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <optional>
#include <system_error>

namespace ac_srv::core::library::detail
{
    namespace fs = std::filesystem;

    namespace
    {
        bool path_exists(const fs::path& p)
        {
            std::error_code ec;
            return fs::exists(p, ec);
        }

        bool is_folder(const fs::path& p)
        {
            std::error_code ec;
            return fs::is_directory(p, ec);
        }

        fs::path if_exists(const fs::path& p)
        {
            return path_exists(p) ? p : fs::path{};
        }

        // Sorted names of the sub-folders of folder.
        std::vector<std::string> subfolders(const fs::path& folder)
        {
            std::vector<std::string> names;
            std::error_code ec;
            for (fs::directory_iterator it{folder, ec}, end; !ec && it != end; it.increment(ec))
            {
                std::error_code type_ec;
                if (it->is_directory(type_ec)) names.push_back(to_utf8(it->path().filename()));
            }
            std::ranges::sort(names);
            return names;
        }

        // 64-bit FNV-1a over the identity of every file an item depends on.
        class Fingerprint
        {
        public:
            void add(std::string_view text)
            {
                for (const char c : text)
                {
                    m_hash ^= static_cast<std::uint8_t>(c);
                    m_hash *= 0x100000001b3ULL;
                }
                m_hash ^= 0xFF;
                m_hash *= 0x100000001b3ULL;
            }

            // Name, size and last write time of a file (or that it is missing).
            void file(const fs::path& p)
            {
                add(to_utf8(p.filename()));
                std::error_code ec;
                const auto size = fs::file_size(p, ec);
                if (ec)
                {
                    add(is_folder(p) ? "dir" : "missing");
                    return;
                }
                const auto time = fs::last_write_time(p, ec);
                add(std::to_string(size));
                add(std::to_string(ec ? 0 : time.time_since_epoch().count()));
            }

            void presence(const fs::path& p)
            {
                add(to_utf8(p.filename()));
                add(path_exists(p) ? "1" : "0");
            }

            [[nodiscard]] std::string str() const
            {
                char buffer[17]{};
                std::to_chars(buffer, buffer + 16, m_hash, 16);
                return buffer;
            }

        private:
            std::uint64_t m_hash = 0xcbf29ce484222325ULL;
        };

        // Reads a metadata JSON file tolerantly, recording problems on diagnostics.
        nlohmann::json read_metadata(const fs::path& file, std::vector<LibraryDiagnostic>& diagnostics)
        {
            const auto bytes = read_file(file);
            if (!bytes)
            {
                diagnostics.push_back({file, "metadata file is missing; using the folder name"});
                return nlohmann::json::object();
            }
            const auto sanitized = sanitize_ac_json(*bytes);
            auto value = nlohmann::json::parse(sanitized.text, nullptr, /*allow_exceptions*/ false);
            if (value.is_discarded() || !value.is_object())
            {
                diagnostics.push_back({file, "metadata is not readable JSON; using the folder name"});
                return nlohmann::json::object();
            }
            if (!sanitized.diagnostics.empty())
            {
                std::string message = "repaired malformed metadata:";
                for (std::size_t i = 0; i < sanitized.diagnostics.size(); ++i)
                {
                    message += (i == 0 ? " " : "; ") + sanitized.diagnostics[i];
                }
                diagnostics.push_back({file, std::move(message)});
            }
            return value;
        }

        // String value of key; numbers are converted, anything else yields fallback.
        std::string text_field(const nlohmann::json& object, const char* key, std::string fallback = {})
        {
            const auto it = object.find(key);
            if (it == object.end()) return fallback;
            if (it->is_string())
            {
                auto value = it->get<std::string>();
                const auto first = value.find_first_not_of(" \t\r\n");
                if (first == std::string::npos) return fallback;
                const auto last = value.find_last_not_of(" \t\r\n");
                return value.substr(first, last - first + 1);
            }
            if (it->is_number_integer()) return std::to_string(it->get<long long>());
            if (it->is_number()) return it->dump();
            return fallback;
        }

        int int_field(const nlohmann::json& object, const char* key)
        {
            const auto it = object.find(key);
            if (it == object.end()) return 0;
            if (it->is_number()) return static_cast<int>(it->get<double>());
            if (!it->is_string()) return 0;
            const auto& text = it->get_ref<const std::string&>();
            const auto first = text.find_first_of("0123456789");
            if (first == std::string::npos) return 0;
            int value = 0;
            std::from_chars(text.data() + first, text.data() + text.size(), value);
            return value;
        }

        std::vector<std::string> tags_field(const nlohmann::json& object)
        {
            std::vector<std::string> tags;
            const auto it = object.find("tags");
            if (it == object.end() || !it->is_array()) return tags;
            for (const auto& tag : *it)
            {
                if (tag.is_string()) tags.push_back(tag.get<std::string>());
            }
            return tags;
        }

        TrackLayout read_layout(const fs::path& ui_folder, std::string layout_id, const std::string& track_id,
                                std::vector<LibraryDiagnostic>& diagnostics)
        {
            const auto info = read_metadata(ui_folder / "ui_track.json", diagnostics);
            TrackLayout layout;
            layout.id = std::move(layout_id);
            layout.name = text_field(info, "name", layout.id.empty() ? track_id : track_id + " (" + layout.id + ")");
            layout.length = text_field(info, "length");
            layout.pitboxes = int_field(info, "pitboxes");
            layout.country = text_field(info, "country");
            layout.preview = if_exists(ui_folder / "preview.png");
            layout.outline = if_exists(ui_folder / "outline.png");
            return layout;
        }

        std::string trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos) return {};
            const auto last = text.find_last_not_of(" \t\r\n");
            return std::string{text.substr(first, last - first + 1)};
        }

        // NAME= of the [LAUNCHER] section of weather.ini, without its ';' comment.
        std::optional<std::string> launcher_name(std::string_view ini)
        {
            bool in_launcher = false;
            while (!ini.empty())
            {
                const auto eol = ini.find('\n');
                auto line = trim(ini.substr(0, eol));
                ini = eol == std::string_view::npos ? std::string_view{} : ini.substr(eol + 1);
                if (line.starts_with('['))
                {
                    in_launcher = line.starts_with("[LAUNCHER]");
                    continue;
                }
                if (in_launcher && line.starts_with("NAME="))
                {
                    auto value = std::string_view{line}.substr(5);
                    value = value.substr(0, value.find(';'));
                    auto name = trim(value);
                    if (!name.empty()) return name;
                }
            }
            return std::nullopt;
        }
    }

    fs::path content_folder(const fs::path& game_root, ItemKind kind)
    {
        switch (kind)
        {
        case ItemKind::Car: return game_root / "content" / "cars";
        case ItemKind::Track: return game_root / "content" / "tracks";
        case ItemKind::Weather: return game_root / "content" / "weather";
        }
        return {};
    }

    std::vector<std::string> list_item_ids(const fs::path& game_root, ItemKind kind)
    {
        return subfolders(content_folder(game_root, kind));
    }

    std::string fingerprint_item(const fs::path& game_root, ItemKind kind, const std::string& id)
    {
        const auto folder = content_folder(game_root, kind) / from_utf8(id);
        Fingerprint fp;
        switch (kind)
        {
        case ItemKind::Car:
        {
            fp.file(folder / "ui" / "ui_car.json");
            fp.presence(folder / "ui" / "badge.png");
            fp.file(folder / "data.acd");
            fp.presence(folder / "data");
            fp.file(folder / "data" / "tyres.ini");
            for (const auto& skin : subfolders(folder / "skins"))
            {
                fp.add(skin);
                fp.file(folder / "skins" / from_utf8(skin) / "ui_skin.json");
                fp.presence(folder / "skins" / from_utf8(skin) / "preview.jpg");
            }
            break;
        }
        case ItemKind::Track:
        {
            const auto ui = folder / "ui";
            fp.file(ui / "ui_track.json");
            fp.presence(ui / "preview.png");
            fp.presence(ui / "outline.png");
            for (const auto& layout : subfolders(ui))
            {
                fp.add(layout);
                fp.file(ui / from_utf8(layout) / "ui_track.json");
                fp.presence(ui / from_utf8(layout) / "preview.png");
                fp.presence(ui / from_utf8(layout) / "outline.png");
            }
            break;
        }
        case ItemKind::Weather:
            fp.file(folder / "weather.ini");
            break;
        }
        return fp.str();
    }

    Car scan_car(const fs::path& game_root, const std::string& id)
    {
        const auto folder = content_folder(game_root, ItemKind::Car) / from_utf8(id);
        Car car;
        car.id = id;
        const auto info = read_metadata(folder / "ui" / "ui_car.json", car.diagnostics);
        car.name = text_field(info, "name", id);
        car.brand = text_field(info, "brand");
        car.car_class = text_field(info, "class");
        car.tags = tags_field(info);
        car.badge = if_exists(folder / "ui" / "badge.png");
        car.has_data_acd = path_exists(folder / "data.acd");
        car.has_data_folder = is_folder(folder / "data");
        car.tyre_compounds = read_tyre_compounds(folder, id, car.diagnostics);

        for (const auto& skin_id : subfolders(folder / "skins"))
        {
            const auto skin_folder = folder / "skins" / from_utf8(skin_id);
            Skin skin;
            skin.id = skin_id;
            nlohmann::json skin_info = nlohmann::json::object();
            if (path_exists(skin_folder / "ui_skin.json"))
            {
                skin_info = read_metadata(skin_folder / "ui_skin.json", car.diagnostics);
            }
            skin.name = text_field(skin_info, "skinname", skin_id);
            skin.driver_name = text_field(skin_info, "drivername");
            skin.team = text_field(skin_info, "team");
            skin.number = text_field(skin_info, "number");
            skin.preview = if_exists(skin_folder / "preview.jpg");
            car.skins.push_back(std::move(skin));
        }
        return car;
    }

    Track scan_track(const fs::path& game_root, const std::string& id)
    {
        const auto folder = content_folder(game_root, ItemKind::Track) / from_utf8(id);
        const auto ui = folder / "ui";
        Track track;
        track.id = id;

        std::vector<std::string> layout_ids;
        for (const auto& name : subfolders(ui))
        {
            if (path_exists(ui / from_utf8(name) / "ui_track.json")) layout_ids.push_back(name);
        }

        if (path_exists(ui / "ui_track.json") || layout_ids.empty())
        {
            track.layouts.push_back(read_layout(ui, {}, id, track.diagnostics));
        }
        for (auto& layout_id : layout_ids)
        {
            const auto layout_ui = ui / from_utf8(layout_id);
            track.layouts.push_back(read_layout(layout_ui, std::move(layout_id), id, track.diagnostics));
        }
        track.name = track.layouts.front().name;
        return track;
    }

    WeatherProfile scan_weather(const fs::path& game_root, const std::string& id)
    {
        const auto ini_file = content_folder(game_root, ItemKind::Weather) / from_utf8(id) / "weather.ini";
        WeatherProfile weather;
        weather.id = id;
        weather.name = id;
        if (const auto ini = read_file(ini_file))
        {
            if (const auto name = launcher_name(*ini))
            {
                weather.name = *name;
            }
            else
            {
                weather.diagnostics.push_back({ini_file, "weather.ini has no [LAUNCHER] NAME; using the folder name"});
            }
        }
        else
        {
            weather.diagnostics.push_back({ini_file, "weather.ini is missing; using the folder name"});
        }
        return weather;
    }
}
