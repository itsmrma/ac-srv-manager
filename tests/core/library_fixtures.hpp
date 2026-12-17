#pragma once

// Fixture helpers for Mod Library tests: real temporary directories populated with
// a minimal Assetto Corsa folder layout.

#include <catch_amalgamated.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace library_fixtures
{
    namespace fs = std::filesystem;

    // A unique, empty directory under the system temp folder, removed on destruction.
    class TempDir
    {
    public:
        TempDir()
        {
            static std::atomic<unsigned> counter{0};
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            m_path = fs::temp_directory_path() /
                     ("ac_srv_tests_" + std::to_string(stamp) + "_" + std::to_string(counter++));
            fs::create_directories(m_path);
        }
        ~TempDir()
        {
            std::error_code ec;
            fs::remove_all(m_path, ec);
        }
        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;

        [[nodiscard]] const fs::path& path() const noexcept { return m_path; }
        [[nodiscard]] fs::path operator/(const fs::path& relative) const { return m_path / relative; }

    private:
        fs::path m_path;
    };

    // Writes bytes verbatim (binary), creating parent folders.
    inline void write_file(const fs::path& file, std::string_view bytes)
    {
        fs::create_directories(file.parent_path());
        std::ofstream out{file, std::ios::binary | std::ios::trunc};
        REQUIRE(out.good());
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }

    // Creates a minimal Game Root: content/cars, content/tracks, system and server/acServer.exe.
    inline void make_game_root(const fs::path& root, bool with_server_executable = true)
    {
        fs::create_directories(root / "content" / "cars");
        fs::create_directories(root / "content" / "tracks");
        fs::create_directories(root / "content" / "weather");
        fs::create_directories(root / "system" / "cfg");
        if (with_server_executable)
        {
            write_file(root / "server" / "acServer.exe", "MZ");
        }
    }

    inline void add_car(const fs::path& root, std::string_view id, std::string_view ui_car_json = "{}")
    {
        write_file(root / "content" / "cars" / id / "ui" / "ui_car.json", ui_car_json);
    }

    inline void add_skin(const fs::path& root, std::string_view car, std::string_view skin, std::string_view ui_skin_json = "{}")
    {
        write_file(root / "content" / "cars" / car / "skins" / skin / "ui_skin.json", ui_skin_json);
    }

    // Single-layout track: ui/ui_track.json.
    inline void add_track(const fs::path& root, std::string_view id, std::string_view ui_track_json = "{}")
    {
        write_file(root / "content" / "tracks" / id / "ui" / "ui_track.json", ui_track_json);
    }

    // One layout of a multi-layout track: ui/<layout>/ui_track.json.
    inline void add_track_layout(const fs::path& root, std::string_view track, std::string_view layout,
                                 std::string_view ui_track_json = "{}")
    {
        write_file(root / "content" / "tracks" / track / "ui" / layout / "ui_track.json", ui_track_json);
        fs::create_directories(root / "content" / "tracks" / track / layout / "data");
    }

    inline void add_weather(const fs::path& root, std::string_view id, std::string_view name)
    {
        write_file(root / "content" / "weather" / id / "weather.ini",
                   "[LAUNCHER]\r\nNAME=" + std::string{name} + "\r\n");
    }

    // Moves a file's last-write time forward so mtime-based change detection sees it.
    inline void touch_later(const fs::path& file, std::chrono::seconds by = std::chrono::seconds{5})
    {
        fs::last_write_time(file, fs::last_write_time(file) + by);
    }
}
