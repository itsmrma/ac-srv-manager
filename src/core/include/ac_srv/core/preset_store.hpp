#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // The files a Server Preset owns, held as their rendered text (UTF-8).
    // Keeping the text itself makes persistence lossless: keys the application does not
    // model yet survive every save, commit and revert untouched.
    struct PresetConfig
    {
        std::string server_cfg;        // server_cfg.ini
        std::string entry_list;        // entry_list.ini
        std::string csp_extra_options; // csp_extra_options.ini
        std::string welcome_message;   // welcome_message.txt
        std::string blacklist;         // blacklist.txt
        std::string cm_content;        // cm_content/content.json: Mod Download Links (Content Manager format)

        friend bool operator==(const PresetConfig&, const PresetConfig&) = default;
    };

    struct PresetFile
    {
        std::string_view file_name;
        std::string PresetConfig::*text;
    };

    // Every file of a PresetConfig, in display order (server_cfg.ini first).
    [[nodiscard]] std::span<const PresetFile> preset_files() noexcept;

    // Configuration of a newly created Server Preset: acServer.exe defaults with the
    // given server name, an empty Entry List, no CSP extra options, Welcome Message or Blacklist.
    [[nodiscard]] PresetConfig default_preset_config(std::string_view server_name);

    // Unified diff of every preset file from the Committed Snapshot to the Draft State,
    // labelled "committed/<file>" and "draft/<file>". Empty when nothing changed.
    [[nodiscard]] std::string diff_preset(const PresetConfig& committed, const PresetConfig& draft);

    struct PresetSummary
    {
        std::string id;    // stable identifier, also the preset's directory name
        std::string name;  // user-visible name
        bool modified{};   // the Draft State differs from the Committed Snapshot
    };

    class PresetStoreError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    // Isolated, file-based storage of Server Presets (ADR 0002, ADR 0005).
    //
    // Each preset lives in its own directory below `root`:
    //   <root>/<id>/preset.ini      name of the preset
    //   <root>/<id>/committed/...   Committed Snapshot (the PresetConfig files)
    //   <root>/<id>/draft/...       Draft State, present only while it differs from the snapshot
    //   <root>/<id>/runtime/...     Runtime Stage of its Server Instance (see stage_export.hpp)
    // Every file is written atomically (temporary file + rename), so a crash leaves either
    // the previous or the new content, never a torn file. The store never touches the Game Root.
    //
    // Operations on an unknown preset id throw PresetStoreError.
    class PresetStore
    {
    public:
        explicit PresetStore(std::filesystem::path root);

        [[nodiscard]] const std::filesystem::path& root() const noexcept { return m_root; }

        // All presets, ordered by name (case-insensitive), then id.
        [[nodiscard]] std::vector<PresetSummary> list() const;

        // Creates a preset committed with default_preset_config(name); returns its id.
        std::string create(std::string_view name);
        // Creates a preset committed with the given configuration (e.g. an imported server); returns its id.
        std::string create_from(std::string_view name, const PresetConfig& config);
        // Creates an independent copy of a preset (snapshot and draft) under a new name.
        std::string duplicate(std::string_view id, std::string_view new_name);
        void rename(std::string_view id, std::string_view new_name);
        void remove(std::string_view id);

        [[nodiscard]] PresetConfig committed(std::string_view id) const;
        // The Draft State when there is one, otherwise the Committed Snapshot.
        [[nodiscard]] PresetConfig working(std::string_view id) const;
        [[nodiscard]] bool is_modified(std::string_view id) const;

        // Persists the working copy as the Draft State (dropping the draft when it equals
        // the Committed Snapshot).
        void save_draft(std::string_view id, const PresetConfig& config);
        // Promotes the Draft State to the Committed Snapshot.
        void commit(std::string_view id);
        // Discards the Draft State, rolling back to the Committed Snapshot.
        void revert(std::string_view id);

        // The preset's Runtime Stage folder, <root>/<id>/runtime (ADR 0002). It may not exist yet;
        // duplicates start without one and remove() deletes it with the preset.
        [[nodiscard]] std::filesystem::path runtime_stage_dir(std::string_view id) const;

        // The preset selected when the application last ran, if it still exists.
        [[nodiscard]] std::optional<std::string> last_selected() const;
        void remember_selection(std::string_view id);

    private:
        [[nodiscard]] std::filesystem::path preset_dir(std::string_view id) const;
        std::string add_preset(const std::string& name, const std::function<void(const std::filesystem::path&)>& fill);

        std::filesystem::path m_root;
    };

    // %LocalAppData%\ac-srv-manager\presets for the current user.
    [[nodiscard]] std::filesystem::path default_preset_store_root();
}
