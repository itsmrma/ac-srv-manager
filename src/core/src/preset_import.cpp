#include <ac_srv/core/preset_import.hpp>

#include <ac_srv/core/config/ini_document.hpp>
#include <ac_srv/core/config/server_settings.hpp>

#include <algorithm>
#include <fstream>
#include <optional>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace ac_srv::core
{
    namespace
    {
        std::optional<std::string> read_file(const fs::path& file)
        {
            std::error_code ec;
            if (!fs::is_regular_file(file, ec))
            {
                return std::nullopt;
            }
            std::ifstream in{file, std::ios::binary};
            if (!in)
            {
                return std::nullopt;
            }
            std::ostringstream text;
            text << in.rdbuf();
            return std::move(text).str();
        }

        std::string read_required(const fs::path& file)
        {
            auto text = read_file(file);
            if (!text)
            {
                throw PresetImportError{"Cannot read " + file.string()};
            }
            return *std::move(text);
        }

        std::string path_name(const fs::path& path)
        {
            const auto text = path.filename().u8string();
            return std::string{text.begin(), text.end()};
        }

        std::string server_name(std::string_view server_cfg)
        {
            auto name = IniDocument::parse(server_cfg).get("SERVER", "NAME").value_or("");
            return name;
        }

        // The file WELCOME_MESSAGE names: absolute, or relative to the folder holding server_cfg.ini
        // or one of its two parents (acServer resolves it against its working directory, which is
        // the parent of cfg/ for a Kunos server and <Game Root>/server for Content Manager presets).
        std::string read_welcome_message(std::string_view server_cfg, const fs::path& cfg_folder)
        {
            const auto value = IniDocument::parse(server_cfg).get("SERVER", "WELCOME_MESSAGE").value_or("");
            if (value.empty())
            {
                return {};
            }
            const auto named = fs::path{std::u8string{value.begin(), value.end()}};
            if (named.is_absolute())
            {
                return read_file(named).value_or("");
            }
            auto folder = cfg_folder;
            for (int level = 0; level < 3 && !folder.empty(); ++level)
            {
                if (auto text = read_file(folder / named))
                {
                    return *std::move(text);
                }
                const auto parent = folder.parent_path();
                if (parent == folder)
                {
                    break;
                }
                folder = parent;
            }
            return {};
        }

        // Points WELCOME_MESSAGE at the preset's own welcome_message.txt (or clears it).
        void adopt_welcome_message(PresetConfig& config, const fs::path& cfg_folder)
        {
            config.welcome_message = read_welcome_message(config.server_cfg, cfg_folder);
            const auto current = IniDocument::parse(config.server_cfg).get("SERVER", "WELCOME_MESSAGE");
            if (current)
            {
                config.server_cfg = wire_welcome_message(config.server_cfg, config.welcome_message);
            }
        }
    }

    ImportedPreset import_server_cfg_pair(const fs::path& server_cfg, const fs::path& entry_list)
    {
        ImportedPreset imported;
        imported.config.server_cfg = read_required(server_cfg);
        imported.config.entry_list = read_required(entry_list);
        const auto cfg_folder = server_cfg.parent_path();
        adopt_welcome_message(imported.config, cfg_folder);

        imported.name = server_name(imported.config.server_cfg);
        if (imported.name.empty())
        {
            // <server>/cfg/server_cfg.ini: name it after the server folder rather than "cfg".
            auto folder = cfg_folder;
            if (path_name(folder) == "cfg" && folder.has_parent_path())
            {
                folder = folder.parent_path();
            }
            imported.name = path_name(folder);
        }
        return imported;
    }

    ImportedPreset import_content_manager_preset(const fs::path& folder)
    {
        ImportedPreset imported;
        imported.config.server_cfg = read_required(folder / "server_cfg.ini");
        imported.config.entry_list = read_file(folder / "entry_list.ini").value_or("");
        imported.config.csp_extra_options = read_file(folder / "csp_extra_options.ini").value_or("");
        imported.config.cm_content = read_file(folder / "cm_content" / "content.json").value_or("");
        imported.config.blacklist = read_file(folder / "blacklist.txt").value_or("");
        adopt_welcome_message(imported.config, folder);

        imported.name = server_name(imported.config.server_cfg);
        if (imported.name.empty())
        {
            imported.name = path_name(folder);
        }
        return imported;
    }

    std::vector<ContentManagerPreset> find_content_manager_presets(const fs::path& game_root)
    {
        std::vector<ContentManagerPreset> presets;
        const auto root = game_root / "server" / "presets";
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(root, ec))
        {
            const auto server_cfg = read_file(entry.path() / "server_cfg.ini");
            if (!server_cfg)
            {
                continue;
            }
            auto name = server_name(*server_cfg);
            presets.push_back({name.empty() ? path_name(entry.path()) : std::move(name), entry.path()});
        }
        std::ranges::sort(presets, {}, [](const ContentManagerPreset& preset) { return preset.folder.filename(); });
        return presets;
    }
}
