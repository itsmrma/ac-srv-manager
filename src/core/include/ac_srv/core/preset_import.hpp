#pragma once

#include <ac_srv/core/preset_store.hpp>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace ac_srv::core
{
    // Importers that turn existing server configurations into a new Server Preset. They only read
    // the source files; PresetStore::create_from() stores the result. The INI text is kept as
    // written (unknown keys and sections included), so an import loses nothing.

    struct ImportedPreset
    {
        std::string name; // suggested preset name: [SERVER] NAME, else the source folder or file name
        PresetConfig config;
    };

    class PresetImportError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    // A server_cfg.ini + entry_list.ini pair, e.g. <Game Root>/server/cfg. The Welcome Message file
    // named by WELCOME_MESSAGE is read too (absolute, or relative to the server_cfg.ini folder or to
    // its parent, acServer's working directory) and WELCOME_MESSAGE is rewired to the preset's own
    // welcome_message.txt. Throws PresetImportError when either INI file cannot be read.
    [[nodiscard]] ImportedPreset import_server_cfg_pair(const std::filesystem::path& server_cfg,
                                                        const std::filesystem::path& entry_list);

    // A Content Manager (or Kunos server manager) server preset: a folder under
    // <Game Root>/server/presets holding server_cfg.ini and entry_list.ini. Content Manager's
    // csp_extra_options.ini, cm_content/content.json and a blacklist.txt in the folder are imported
    // as well. Throws PresetImportError when the folder has no server_cfg.ini.
    [[nodiscard]] ImportedPreset import_content_manager_preset(const std::filesystem::path& folder);

    struct ContentManagerPreset
    {
        std::string name; // [SERVER] NAME, else the folder name
        std::filesystem::path folder;

        friend bool operator==(const ContentManagerPreset&, const ContentManagerPreset&) = default;
    };

    // The server presets Content Manager keeps in <Game Root>/server/presets, ordered by folder name.
    [[nodiscard]] std::vector<ContentManagerPreset> find_content_manager_presets(const std::filesystem::path& game_root);
}
