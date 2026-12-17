#include <ac_srv/core/preset_store.hpp>

#include <ac_srv/core/product.hpp>
#include <ac_srv/core/unified_diff.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace ac_srv::core
{
    namespace
    {
        constexpr std::array kPresetFiles{
            PresetFile{"server_cfg.ini", &PresetConfig::server_cfg},
            PresetFile{"entry_list.ini", &PresetConfig::entry_list},
            PresetFile{"csp_extra_options.ini", &PresetConfig::csp_extra_options},
            PresetFile{"welcome_message.txt", &PresetConfig::welcome_message},
            PresetFile{"blacklist.txt", &PresetConfig::blacklist},
            PresetFile{"cm_content/content.json", &PresetConfig::cm_content},
        };

        constexpr std::string_view kMetadataFile = "preset.ini";
        constexpr std::string_view kStateFile = "state.ini";
        constexpr std::string_view kCommittedDir = "committed";
        constexpr std::string_view kDraftDir = "draft";
        constexpr std::string_view kNameKey = "NAME=";
        constexpr std::string_view kLastSelectedKey = "LAST_SELECTED=";

        // ---- files -------------------------------------------------------------------

        std::string read_text(const fs::path& path)
        {
            std::ifstream in{path, std::ios::binary};
            if (!in)
            {
                return {};
            }
            std::ostringstream text;
            text << in.rdbuf();
            return std::move(text).str();
        }

        // Writes the whole file to a sibling temporary file, then renames it over the
        // target, so readers (and a crash) see either the old or the new content.
        void write_text_atomically(const fs::path& path, std::string_view text)
        {
            fs::create_directories(path.parent_path());
            auto temp = path;
            temp += ".tmp";
            {
                std::ofstream out{temp, std::ios::binary | std::ios::trunc};
                out.write(text.data(), static_cast<std::streamsize>(text.size()));
                out.flush();
                if (!out)
                {
                    throw PresetStoreError{"Cannot write " + temp.string()};
                }
            }
            std::error_code ec;
            fs::rename(temp, path, ec);
            if (ec)
            {
                fs::remove(temp, ec);
                throw PresetStoreError{"Cannot replace " + path.string()};
            }
        }

        PresetConfig read_config(const fs::path& dir)
        {
            PresetConfig config;
            for (const auto& file : kPresetFiles)
            {
                config.*file.text = read_text(dir / file.file_name);
            }
            return config;
        }

        void write_config(const fs::path& dir, const PresetConfig& config)
        {
            for (const auto& file : kPresetFiles)
            {
                const auto path = dir / file.file_name;
                const auto& text = config.*file.text;
                if (!fs::exists(path) || read_text(path) != text)
                {
                    write_text_atomically(path, text);
                }
            }
        }

        // Moves a directory out of the way under a hidden name, then deletes it, so it
        // disappears from listings in one step.
        void remove_directory(const fs::path& dir)
        {
            if (!fs::exists(dir))
            {
                return;
            }
            auto trash = dir.parent_path() / ("." + dir.filename().string() + ".deleted");
            std::error_code ec;
            fs::remove_all(trash, ec);
            fs::rename(dir, trash, ec);
            fs::remove_all(ec ? dir : trash, ec);
            if (ec)
            {
                throw PresetStoreError{"Cannot delete " + dir.string()};
            }
        }

        // ---- metadata ----------------------------------------------------------------

        std::string value_of(std::string_view ini, std::string_view key)
        {
            std::size_t pos = 0;
            while (pos < ini.size())
            {
                auto end = ini.find('\n', pos);
                if (end == std::string_view::npos)
                {
                    end = ini.size();
                }
                auto line = ini.substr(pos, end - pos);
                if (!line.empty() && line.back() == '\r')
                {
                    line.remove_suffix(1);
                }
                if (line.starts_with(key))
                {
                    return std::string{line.substr(key.size())};
                }
                pos = end + 1;
            }
            return {};
        }

        std::string clean_name(std::string_view name)
        {
            std::string result;
            for (const char c : name)
            {
                result += (c == '\r' || c == '\n' || c == '\t') ? ' ' : c;
            }
            const auto first = result.find_first_not_of(' ');
            if (first == std::string::npos)
            {
                throw PresetStoreError{"A Server Preset name cannot be empty"};
            }
            return result.substr(first, result.find_last_not_of(' ') - first + 1);
        }

        void write_name(const fs::path& dir, std::string_view name)
        {
            write_text_atomically(dir / kMetadataFile, "[PRESET]\n" + std::string{kNameKey} + std::string{name} + "\n");
        }

        // ---- identifiers -------------------------------------------------------------

        bool is_valid_id(std::string_view id)
        {
            return !id.empty() && id.size() <= 64 && std::ranges::all_of(id, [](char c) {
                       return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
                   });
        }

        std::string slug_of(std::string_view name)
        {
            std::string slug;
            for (const char c : name)
            {
                if (slug.size() >= 40)
                {
                    break;
                }
                if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
                {
                    slug += c;
                }
                else if (c >= 'A' && c <= 'Z')
                {
                    slug += static_cast<char>(c - 'A' + 'a');
                }
                else if (!slug.empty() && slug.back() != '-')
                {
                    slug += '-';
                }
            }
            while (!slug.empty() && slug.back() == '-')
            {
                slug.pop_back();
            }
            return slug.empty() ? std::string{"preset"} : slug;
        }

        std::string to_lower_ascii(std::string_view text)
        {
            std::string lower{text};
            std::ranges::transform(lower, lower.begin(), [](char c) {
                return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
            });
            return lower;
        }
    }

    std::span<const PresetFile> preset_files() noexcept
    {
        return kPresetFiles;
    }

    PresetConfig default_preset_config(std::string_view server_name)
    {
        PresetConfig config;
        config.server_cfg = "[SERVER]\n"
                            "NAME=" + std::string{server_name} + "\n"
                            "CARS=\n"
                            "CONFIG_TRACK=\n"
                            "TRACK=\n"
                            "SUN_ANGLE=48\n"
                            "PASSWORD=\n"
                            "ADMIN_PASSWORD=\n"
                            "UDP_PORT=9600\n"
                            "TCP_PORT=9600\n"
                            "HTTP_PORT=8081\n"
                            "PICKUP_MODE_ENABLED=1\n"
                            "LOOP_MODE=1\n"
                            "SLEEP_TIME=1\n"
                            "CLIENT_SEND_INTERVAL_HZ=18\n"
                            "SEND_BUFFER_SIZE=0\n"
                            "RECV_BUFFER_SIZE=0\n"
                            "RACE_OVER_TIME=180\n"
                            "KICK_QUORUM=85\n"
                            "VOTING_QUORUM=80\n"
                            "VOTE_DURATION=20\n"
                            "BLACKLIST_MODE=1\n"
                            "FUEL_RATE=100\n"
                            "DAMAGE_MULTIPLIER=100\n"
                            "TYRE_WEAR_RATE=100\n"
                            "ALLOWED_TYRES_OUT=2\n"
                            "ABS_ALLOWED=1\n"
                            "TC_ALLOWED=1\n"
                            "STABILITY_ALLOWED=0\n"
                            "AUTOCLUTCH_ALLOWED=0\n"
                            "TYRE_BLANKETS_ALLOWED=0\n"
                            "FORCE_VIRTUAL_MIRROR=1\n"
                            "REGISTER_TO_LOBBY=1\n"
                            "MAX_CLIENTS=18\n"
                            "UDP_PLUGIN_LOCAL_PORT=0\n"
                            "UDP_PLUGIN_ADDRESS=\n"
                            "AUTH_PLUGIN_ADDRESS=\n"
                            "LEGAL_TYRES=\n"
                            "WELCOME_MESSAGE=\n"
                            "\n"
                            "[PRACTICE]\n"
                            "NAME=Practice\n"
                            "TIME=10\n"
                            "IS_OPEN=1\n"
                            "\n"
                            "[QUALIFY]\n"
                            "NAME=Qualify\n"
                            "TIME=10\n"
                            "IS_OPEN=1\n"
                            "\n"
                            "[RACE]\n"
                            "NAME=Race\n"
                            "LAPS=5\n"
                            "WAIT_TIME=60\n"
                            "IS_OPEN=1\n"
                            "\n"
                            "[DYNAMIC_TRACK]\n"
                            "SESSION_START=89\n"
                            "RANDOMNESS=3\n"
                            "SESSION_TRANSFER=80\n"
                            "LAP_GAIN=50\n"
                            "\n"
                            "[WEATHER_0]\n"
                            "GRAPHICS=3_clear\n"
                            "BASE_TEMPERATURE_AMBIENT=18\n"
                            "BASE_TEMPERATURE_ROAD=6\n"
                            "VARIATION_AMBIENT=1\n"
                            "VARIATION_ROAD=1\n";
        return config;
    }

    std::string diff_preset(const PresetConfig& committed, const PresetConfig& draft)
    {
        std::string diff;
        for (const auto& file : kPresetFiles)
        {
            diff += unified_diff(committed.*file.text,
                                 draft.*file.text,
                                 "committed/" + std::string{file.file_name},
                                 "draft/" + std::string{file.file_name});
        }
        return diff;
    }

    PresetStore::PresetStore(std::filesystem::path root) : m_root{std::move(root)} {}

    std::filesystem::path PresetStore::preset_dir(std::string_view id) const
    {
        if (is_valid_id(id))
        {
            auto dir = m_root / std::string{id};
            if (fs::is_regular_file(dir / kMetadataFile))
            {
                return dir;
            }
        }
        throw PresetStoreError{"Unknown Server Preset: " + std::string{id}};
    }

    std::vector<PresetSummary> PresetStore::list() const
    {
        std::vector<PresetSummary> presets;
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator{m_root, ec})
        {
            // Preset ids are ASCII; skip anything else without a lossy narrow conversion.
            const auto wide = entry.path().filename().wstring();
            if (!std::ranges::all_of(wide, [](wchar_t c) { return c < 0x80; }))
            {
                continue;
            }
            std::string id;
            for (const wchar_t c : wide)
            {
                id += static_cast<char>(c);
            }
            if (!entry.is_directory() || !is_valid_id(id) || !fs::is_regular_file(entry.path() / kMetadataFile))
            {
                continue;
            }
            presets.push_back({id, value_of(read_text(entry.path() / kMetadataFile), kNameKey), is_modified(id)});
        }
        std::ranges::sort(presets, [](const PresetSummary& a, const PresetSummary& b) {
            const auto la = to_lower_ascii(a.name);
            const auto lb = to_lower_ascii(b.name);
            return la != lb ? la < lb : a.id < b.id;
        });
        return presets;
    }

    std::string PresetStore::create(std::string_view name)
    {
        const auto clean = clean_name(name);
        return add_preset(clean, [&](const fs::path& staging) {
            write_config(staging / kCommittedDir, default_preset_config(clean));
        });
    }

    std::string PresetStore::create_from(std::string_view name, const PresetConfig& config)
    {
        const auto clean = clean_name(name);
        return add_preset(clean, [&](const fs::path& staging) { write_config(staging / kCommittedDir, config); });
    }

    std::string PresetStore::duplicate(std::string_view id, std::string_view new_name)
    {
        const auto source = preset_dir(id);
        const auto clean = clean_name(new_name);
        return add_preset(clean, [&](const fs::path& staging) {
            for (const auto state : {kCommittedDir, kDraftDir})
            {
                if (fs::is_directory(source / state))
                {
                    write_config(staging / state, read_config(source / state));
                }
            }
        });
    }

    std::string PresetStore::add_preset(const std::string& name, const std::function<void(const fs::path&)>& fill)
    {
        fs::create_directories(m_root);
        const auto base = slug_of(name);
        auto id = base;
        for (int n = 2; fs::exists(m_root / id); ++n)
        {
            id = base + "-" + std::to_string(n);
        }

        // Build the preset under a hidden name, then reveal it with a single rename, so a
        // preset is either listed complete or not at all.
        const auto staging = m_root / ("." + id + ".new");
        std::error_code ec;
        fs::remove_all(staging, ec);
        fill(staging);
        write_name(staging, name);
        fs::rename(staging, m_root / id);
        return id;
    }

    std::filesystem::path PresetStore::runtime_stage_dir(std::string_view id) const
    {
        return preset_dir(id) / "runtime";
    }

    void PresetStore::rename(std::string_view id, std::string_view new_name)
    {
        write_name(preset_dir(id), clean_name(new_name));
    }

    void PresetStore::remove(std::string_view id)
    {
        remove_directory(preset_dir(id));
    }

    PresetConfig PresetStore::committed(std::string_view id) const
    {
        return read_config(preset_dir(id) / kCommittedDir);
    }

    PresetConfig PresetStore::working(std::string_view id) const
    {
        const auto dir = preset_dir(id);
        const auto draft = dir / kDraftDir;
        return read_config(fs::is_directory(draft) ? draft : dir / kCommittedDir);
    }

    bool PresetStore::is_modified(std::string_view id) const
    {
        const auto dir = preset_dir(id);
        const auto draft = dir / kDraftDir;
        return fs::is_directory(draft) && read_config(draft) != read_config(dir / kCommittedDir);
    }

    void PresetStore::save_draft(std::string_view id, const PresetConfig& config)
    {
        const auto dir = preset_dir(id);
        if (config == read_config(dir / kCommittedDir))
        {
            remove_directory(dir / kDraftDir);
            return;
        }
        write_config(dir / kDraftDir, config);
    }

    void PresetStore::commit(std::string_view id)
    {
        const auto dir = preset_dir(id);
        const auto draft = dir / kDraftDir;
        if (!fs::is_directory(draft))
        {
            return;
        }
        // The draft is removed only after every committed file is replaced, so an
        // interrupted commit keeps the edits in the Draft State and can simply be repeated.
        write_config(dir / kCommittedDir, read_config(draft));
        remove_directory(draft);
    }

    void PresetStore::revert(std::string_view id)
    {
        remove_directory(preset_dir(id) / kDraftDir);
    }

    std::optional<std::string> PresetStore::last_selected() const
    {
        auto id = value_of(read_text(m_root / kStateFile), kLastSelectedKey);
        if (!is_valid_id(id) || !fs::is_regular_file(m_root / id / kMetadataFile))
        {
            return std::nullopt;
        }
        return id;
    }

    void PresetStore::remember_selection(std::string_view id)
    {
        (void)preset_dir(id); // rejects unknown presets
        write_text_atomically(m_root / kStateFile, "[STATE]\n" + std::string{kLastSelectedKey} + std::string{id} + "\n");
    }

    std::filesystem::path default_preset_store_root()
    {
        wchar_t* local_app_data = nullptr;
        std::size_t length = 0;
        if (_wdupenv_s(&local_app_data, &length, L"LOCALAPPDATA") != 0 || local_app_data == nullptr)
        {
            throw PresetStoreError{"%LocalAppData% is not set"};
        }
        fs::path root{local_app_data};
        std::free(local_app_data);
        return root / std::string{product_info().name} / "presets";
    }
}
