#pragma once

// Fixture helpers for Mod Library tests: real temporary directories populated with
// a minimal Assetto Corsa folder layout.

#include <catch_amalgamated.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

    // Packs files the way Kunos data.acd archives are laid out: an optional -1111 header,
    // then per file an int32 name length, the name, an int32 byte count and one int32 per
    // byte, each byte offset by the matching character of the car's key.
    inline std::string pack_acd(std::string_view key, const std::vector<std::pair<std::string, std::string>>& files,
                                bool with_header = false)
    {
        std::string out;
        auto put_int = [&](std::int32_t value) {
            const auto bits = static_cast<std::uint32_t>(value);
            for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<char>((bits >> shift) & 0xFF));
        };
        if (with_header)
        {
            put_int(-1111);
            put_int(0);
        }
        for (const auto& [name, data] : files)
        {
            put_int(static_cast<std::int32_t>(name.size()));
            out += name;
            put_int(static_cast<std::int32_t>(data.size()));
            for (std::size_t i = 0; i < data.size(); ++i)
            {
                put_int(static_cast<std::uint8_t>(static_cast<std::uint8_t>(data[i]) +
                                                  static_cast<std::uint8_t>(key[i % key.size()])));
            }
        }
        return out;
    }

    // Keys of stock cars, as found by decoding the data.acd files Kunos ships.
    inline constexpr std::string_view kAbarth500AcdKey = "7-248-6-221-246-250-21-49";
    inline constexpr std::string_view kFerrari488Gt3AcdKey = "152-97-206-86-220-92-8-52";

    // A minimal tyres.ini with one compound.
    inline std::string single_compound_tyres(std::string_view short_name, std::string_view name)
    {
        return "[HEADER]\r\nVERSION=10\r\n\r\n[FRONT]\r\nNAME=" + std::string{name} + "\r\nSHORT_NAME=" +
               std::string{short_name} + "\r\n\r\n[REAR]\r\nNAME=" + std::string{name} + "\r\nSHORT_NAME=" +
               std::string{short_name} + "\r\n";
    }
}
