#include <ac_srv/core/stage_export.hpp>

#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/config/csp_extensions.hpp>
#include <ac_srv/core/config/entry_list.hpp>
#include <ac_srv/core/config/ini_document.hpp>
#include <ac_srv/core/config/mod_download_links.hpp>
#include <ac_srv/core/config/server_settings.hpp>

#include "zip_writer.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <optional>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace ac_srv::core
{
    namespace
    {
        const fs::path kTracks = fs::path{"content"} / "tracks";

        bool has_visible_text(std::string_view text)
        {
            return text.find_first_not_of(" \t\r\n") != std::string_view::npos;
        }

        // The Car ids acServer verifies: CARS, then Entry Slot models not already listed.
        std::vector<std::string> staged_cars(const ContentSelection& selection, std::string_view entry_list)
        {
            std::vector<std::string> cars;
            auto add = [&](const std::string& id) {
                if (!id.empty() && std::ranges::find(cars, id) == cars.end())
                {
                    cars.push_back(id);
                }
            };
            std::ranges::for_each(selection.cars, add);
            for (const auto& slot : read_entry_list(entry_list))
            {
                add(slot.model);
            }
            return cars;
        }

        void plan_car(StagePlan& plan, const fs::path& game_root, const std::string& car)
        {
            const auto folder = game_root / "content" / "cars" / car;
            const auto target = fs::path{"content"} / "cars" / car;
            std::error_code ec;
            if (fs::is_regular_file(folder / "data.acd", ec))
            {
                plan.copies.push_back({folder / "data.acd", target / "data.acd"});
            }
            else if (fs::is_directory(folder / "data", ec))
            {
                plan.copies.push_back({folder / "data", target / "data", true});
            }
            else
            {
                plan.gaps.push_back({StageGapKind::CarData, car, folder / "data.acd"});
            }
        }

        // Where acServer looks for the track: "content/tracks/" + TRACK as written. A CSP prefix
        // ("csp/2144/../track") resolves lexically on Windows, but a Linux kernel walks every
        // component, so the folders before each ".." are created too.
        fs::path track_stage_folder(StagePlan& plan, std::string_view raw_track, const std::string& track)
        {
            const fs::path fallback = kTracks / track;
            if (raw_track.find("..") == std::string_view::npos)
            {
                return fallback;
            }
            fs::path current = kTracks;
            std::vector<fs::path> helpers;
            for (const auto& part : fs::path{std::string{raw_track}})
            {
                if (part == "..")
                {
                    if (current == kTracks)
                    {
                        return fallback; // would leave content/tracks
                    }
                    helpers.push_back(current);
                    current = current.parent_path();
                }
                else if (!part.empty() && part != ".")
                {
                    current /= part;
                }
            }
            for (auto& helper : helpers)
            {
                if (std::ranges::find(plan.directories, helper) == plan.directories.end())
                {
                    plan.directories.push_back(std::move(helper));
                }
            }
            return current;
        }

        void plan_track(StagePlan& plan, const fs::path& game_root, const ContentSelection& selection, std::string_view raw_track)
        {
            if (selection.track.empty())
            {
                return;
            }
            const auto source = game_root / "content" / "tracks" / selection.track;
            const auto target = track_stage_folder(plan, raw_track, selection.track);
            const auto& layout = selection.config_track;
            const auto models = layout.empty() ? fs::path{"models.ini"} : fs::path{"models_" + layout + ".ini"};
            const auto data = layout.empty() ? fs::path{"data"} : fs::path{layout} / "data";

            std::error_code ec;
            auto add = [&](const fs::path& relative, std::optional<StageGapKind> gap) {
                if (fs::is_regular_file(source / relative, ec))
                {
                    plan.copies.push_back({source / relative, target / relative});
                }
                else if (gap)
                {
                    plan.gaps.push_back({*gap, selection.track, source / relative});
                }
            };
            add(models, StageGapKind::TrackModels);
            add(data / "surfaces.ini", StageGapKind::TrackSurfaces);
            add(data / "drs_zones.ini", std::nullopt); // only tracks with DRS zones have one
        }

        // Fixed setups named by Entry Slots (FIXED_SETUP, relative to the server's setups folder),
        // copied from <Game Root>/server/setups when they exist there. Names that would leave that
        // folder are ignored.
        void plan_fixed_setups(StagePlan& plan, const fs::path& game_root, std::string_view entry_list)
        {
            const auto setups = game_root / "server" / "setups";
            std::vector<fs::path> planned;
            for (const auto& slot : read_entry_list(entry_list))
            {
                if (slot.fixed_setup.empty())
                {
                    continue;
                }
                const auto relative = fs::path{slot.fixed_setup}.lexically_normal();
                if (relative.is_absolute() || relative.has_root_name() || relative.empty() || *relative.begin() == "..")
                {
                    continue;
                }
                std::error_code ec;
                if (fs::is_regular_file(setups / relative, ec) && std::ranges::find(planned, relative) == planned.end())
                {
                    planned.push_back(relative);
                    plan.copies.push_back({setups / relative, fs::path{"setups"} / relative});
                }
            }
        }

        std::string read_binary(const fs::path& file)
        {
            std::ifstream in{file, std::ios::binary};
            if (!in)
            {
                throw StageError{"Cannot read " + file.string()};
            }
            std::ostringstream bytes;
            bytes << in.rdbuf();
            return std::move(bytes).str();
        }

        void write_binary(const fs::path& file, std::string_view bytes)
        {
            fs::create_directories(file.parent_path());
            std::ofstream out{file, std::ios::binary | std::ios::trunc};
            out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            out.flush();
            if (!out)
            {
                throw StageError{"Cannot write " + file.string()};
            }
        }

        // A sibling path that does not exist yet, for building output before revealing it.
        fs::path partial_sibling(const fs::path& target)
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            auto partial = target;
            partial += ".partial-" + std::to_string(stamp);
            return partial;
        }

        std::string zip_name(const fs::path& relative)
        {
            const auto text = relative.generic_u8string();
            return std::string{text.begin(), text.end()};
        }

        constexpr std::string_view kWindowsScript =
            "@echo off\r\n"
            "rem Starts the Assetto Corsa server from this folder.\r\n"
            "cd /d \"%~dp0\"\r\n"
            "acServer.exe %*\r\n";

        constexpr std::string_view kLinuxScript =
            "#!/bin/sh\n"
            "# Starts the Assetto Corsa server from this folder.\n"
            "cd \"$(dirname \"$0\")\" || exit 1\n"
            "chmod +x ./acServer\n"
            "exec ./acServer \"$@\"\n";
    }

    StagePlan plan_runtime_stage(const PresetConfig& config, const fs::path& game_root)
    {
        StagePlan plan;
        const auto selection = read_content_selection(config.server_cfg);
        const auto raw_track = IniDocument::parse(config.server_cfg).get("SERVER", "TRACK").value_or("");

        // acServer never reads csp_extra_options.ini: CSP clients receive it inside the Welcome Message.
        const auto welcome = welcome_message_with_csp_options(config.welcome_message, config.csp_extra_options);
        plan.texts.push_back({fs::path{"cfg"} / "server_cfg.ini", wire_welcome_message(config.server_cfg, welcome)});
        plan.texts.push_back({fs::path{"cfg"} / "entry_list.ini", config.entry_list});
        if (has_visible_text(welcome))
        {
            plan.texts.push_back({fs::path{kWelcomeMessageFile}, welcome});
        }
        plan.texts.push_back({"blacklist.txt", config.blacklist});
        if (auto content = cm_content_for(config.cm_content, selection); !content.empty())
        {
            plan.texts.push_back({fs::path{"cm_content"} / "content.json", std::move(content)});
        }

        for (const auto& car : staged_cars(selection, config.entry_list))
        {
            plan_car(plan, game_root, car);
        }
        plan_track(plan, game_root, selection, raw_track);
        plan_fixed_setups(plan, game_root, config.entry_list);

        const auto system_surfaces = game_root / "system" / "data" / "surfaces.ini";
        if (std::error_code ec; fs::is_regular_file(system_surfaces, ec))
        {
            plan.copies.push_back({system_surfaces, fs::path{"system"} / "data" / "surfaces.ini"});
        }
        else
        {
            plan.gaps.push_back({StageGapKind::SystemSurfaces, {}, system_surfaces});
        }

        plan.directories.push_back("results");
        return plan;
    }

    StagePlan plan_server_package(const PresetConfig& config, const fs::path& game_root, ServerPlatform platform)
    {
        auto plan = plan_runtime_stage(config, game_root);
        const bool is_linux = platform == ServerPlatform::Linux;
        const fs::path binary_name = is_linux ? "acServer" : "acServer.exe";
        const auto binary = game_root / "server" / binary_name;
        if (std::error_code ec; fs::is_regular_file(binary, ec))
        {
            plan.copies.push_back({binary, binary_name, false, is_linux});
        }
        else
        {
            plan.gaps.push_back({StageGapKind::ServerBinary, {}, binary});
        }
        if (is_linux)
        {
            plan.texts.push_back({"start-server.sh", std::string{kLinuxScript}, true});
        }
        else
        {
            plan.texts.push_back({"start-server.bat", std::string{kWindowsScript}});
        }
        return plan;
    }

    void write_stage_folder(const StagePlan& plan, const fs::path& folder)
    {
        std::error_code ec;
        if (fs::exists(folder, ec) && !(fs::is_directory(folder, ec) && fs::is_empty(folder, ec)))
        {
            throw StageError{"The folder " + folder.string() + " is not empty"};
        }

        // Build next to the target and reveal it with one rename, so a failed export leaves nothing behind.
        const auto partial = partial_sibling(folder);
        try
        {
            fs::create_directories(partial);
            for (const auto& text : plan.texts)
            {
                write_binary(partial / text.path, text.text);
            }
            for (const auto& copy : plan.copies)
            {
                const auto target = partial / copy.path;
                fs::create_directories(target.parent_path());
                if (copy.directory)
                {
                    fs::copy(copy.source, target, fs::copy_options::recursive);
                }
                else
                {
                    fs::copy_file(copy.source, target, fs::copy_options::overwrite_existing);
                }
            }
            for (const auto& dir : plan.directories)
            {
                fs::create_directories(partial / dir);
            }
            if (fs::exists(folder, ec))
            {
                fs::remove(folder);
            }
            fs::rename(partial, folder);
        }
        catch (const fs::filesystem_error& error)
        {
            fs::remove_all(partial, ec);
            throw StageError{error.what()};
        }
        catch (...)
        {
            fs::remove_all(partial, ec);
            throw;
        }
    }

    void refresh_runtime_stage(const StagePlan& plan, const fs::path& folder)
    {
        const auto fresh = partial_sibling(folder);
        write_stage_folder(plan, fresh);

        std::error_code ec;
        if (!fs::exists(folder, ec))
        {
            fs::rename(fresh, folder, ec);
            if (ec)
            {
                fs::remove_all(fresh, ec);
                throw StageError{"Cannot create the Runtime Stage " + folder.string()};
            }
            return;
        }

        // Move the old stage aside first: Windows refuses while a process still works in it,
        // and the old stage is then left as it was.
        auto old = folder;
        old += ".old-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        fs::rename(folder, old, ec);
        if (ec)
        {
            std::error_code ignored;
            fs::remove_all(fresh, ignored);
            throw StageError{"Cannot replace the Runtime Stage " + folder.string() + ": " + ec.message()};
        }
        fs::rename(fresh, folder, ec);
        if (ec)
        {
            std::error_code ignored;
            fs::rename(old, folder, ignored);
            fs::remove_all(fresh, ignored);
            throw StageError{"Cannot replace the Runtime Stage " + folder.string() + ": " + ec.message()};
        }

        // Session results of earlier runs survive restaging.
        if (fs::is_directory(old / "results", ec))
        {
            fs::remove_all(folder / "results", ec);
            fs::rename(old / "results", folder / "results", ec);
            if (ec)
            {
                fs::create_directories(folder / "results", ec);
            }
        }
        fs::remove_all(old, ec);
    }

    void write_stage_zip(const StagePlan& plan, const fs::path& zip_file)
    {
        const auto partial = partial_sibling(zip_file);
        std::error_code ec;
        try
        {
            if (zip_file.has_parent_path())
            {
                fs::create_directories(zip_file.parent_path());
            }
            {
                std::ofstream out{partial, std::ios::binary | std::ios::trunc};
                if (!out)
                {
                    throw StageError{"Cannot write " + partial.string()};
                }
                detail::ZipWriter zip{out};
                for (const auto& dir : plan.directories)
                {
                    zip.add_directory(zip_name(dir));
                }
                for (const auto& text : plan.texts)
                {
                    zip.add_file(zip_name(text.path), text.text, text.executable);
                }
                for (const auto& copy : plan.copies)
                {
                    if (!copy.directory)
                    {
                        zip.add_file(zip_name(copy.path), read_binary(copy.source), copy.executable);
                        continue;
                    }
                    std::vector<fs::path> files;
                    for (const auto& entry : fs::recursive_directory_iterator(copy.source))
                    {
                        if (entry.is_regular_file())
                        {
                            files.push_back(entry.path());
                        }
                    }
                    std::ranges::sort(files);
                    for (const auto& file : files)
                    {
                        zip.add_file(zip_name(copy.path / fs::relative(file, copy.source)), read_binary(file), copy.executable);
                    }
                }
                zip.finish();
            }
            fs::rename(partial, zip_file);
        }
        catch (const fs::filesystem_error& error)
        {
            fs::remove(partial, ec);
            throw StageError{error.what()};
        }
        catch (const std::length_error& error)
        {
            fs::remove(partial, ec);
            throw StageError{error.what()};
        }
        catch (...)
        {
            fs::remove(partial, ec);
            throw;
        }
    }
}
