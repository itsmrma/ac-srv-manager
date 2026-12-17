#pragma once

#include <ac_srv/core/preset_store.hpp>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace ac_srv::core
{
    // Stage & Export: the one pipeline that turns a Server Preset into the folder acServer runs in.
    // It powers both local Runtime Stages (ADR 0002) and Server Package exports for remote
    // Windows and Linux hosts. A stage holds the rendered configuration and only the small
    // checksum files acServer verifies, copied from the Game Root; the Game Root is never written.
    //
    // Layout of a stage (paths relative to its root, which is acServer's working directory):
    //   cfg/server_cfg.ini, cfg/entry_list.ini
    //   welcome_message.txt              Welcome Message + CSP extra options (WELCOME_MESSAGE points here)
    //   blacklist.txt
    //   cm_content/content.json          Mod Download Links, when any are offered
    //   content/cars/<car>/data.acd      or the car's unpacked data/ folder
    //   content/tracks/<track>/...       models*.ini, data/surfaces.ini, data/drs_zones.ini
    //   system/data/surfaces.ini
    //   setups/<FIXED_SETUP>             fixed setups named by Entry Slots, from <Game Root>/server/setups
    //   results/
    // Server Packages add the acServer binary and a launch script.

    enum class ServerPlatform
    {
        Windows, // acServer.exe + start-server.bat
        Linux,   // acServer + start-server.sh
    };

    // A file written from text the pipeline renders.
    struct StagedText
    {
        std::filesystem::path path; // relative to the stage root
        std::string text;
        bool executable = false; // marked executable in ZIP archives (Linux launch script)

        friend bool operator==(const StagedText&, const StagedText&) = default;
    };

    // A file or folder copied from the Game Root.
    struct StagedCopy
    {
        std::filesystem::path source; // absolute, inside the Game Root
        std::filesystem::path path;   // relative to the stage root
        bool directory = false;       // copy the folder recursively (an unpacked car data/ folder)
        bool executable = false;      // marked executable in ZIP archives (Linux acServer)

        friend bool operator==(const StagedCopy&, const StagedCopy&) = default;
    };

    // A checksum or server file the Game Root does not provide.
    enum class StageGapKind
    {
        CarData,        // content/cars/<car> has neither data.acd nor data/
        TrackSurfaces,  // the Track Layout's data/surfaces.ini
        TrackModels,    // the Track Layout's models.ini / models_<layout>.ini
        SystemSurfaces, // system/data/surfaces.ini
        ServerBinary,   // server/acServer.exe or server/acServer
    };

    struct StageGap
    {
        StageGapKind kind;
        std::string content_id;         // Car or Track id; empty for system and server files
        std::filesystem::path expected; // where the file was looked for, inside the Game Root

        friend bool operator==(const StageGap&, const StageGap&) = default;
    };

    struct StagePlan
    {
        std::vector<StagedText> texts;
        std::vector<StagedCopy> copies;
        std::vector<std::filesystem::path> directories; // created even when empty
        std::vector<StageGap> gaps;                     // files that could not be planned
    };

    // The Runtime Stage of a preset: rendered configuration and checksum files, without the
    // server binary (a Server Instance runs the Game Root's acServer.exe in the stage).
    //
    // The Welcome Message sent to clients carries csp_extra_options.ini (acServer never reads
    // that file), and WELCOME_MESSAGE is rewired to welcome_message.txt accordingly. Cars are
    // CARS plus every Entry Slot model; track files follow TRACK as written, so a CSP
    // "csp/<version>/../<track>" prefix resolves on Windows and Linux alike.
    [[nodiscard]] StagePlan plan_runtime_stage(const PresetConfig& config, const std::filesystem::path& game_root);

    // A Server Package: the Runtime Stage plus the platform's acServer binary from
    // <Game Root>/server and a launch script.
    [[nodiscard]] StagePlan plan_server_package(const PresetConfig& config, const std::filesystem::path& game_root,
                                                ServerPlatform platform);

    class StageError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    // Writes the plan into `folder`, which must not exist or be empty (throws StageError otherwise).
    void write_stage_folder(const StagePlan& plan, const std::filesystem::path& folder);

    // Brings a Runtime Stage up to date with the plan: everything in `folder` is replaced except
    // results/, where acServer keeps the session results of earlier runs. The folder may not exist
    // yet. Throws StageError when the old stage cannot be moved away (a Server Instance still runs
    // in it); the old stage is then left untouched.
    void refresh_runtime_stage(const StagePlan& plan, const std::filesystem::path& folder);

    // Writes the plan as a ZIP archive, replacing `zip_file` only once the archive is complete.
    void write_stage_zip(const StagePlan& plan, const std::filesystem::path& zip_file);
}
