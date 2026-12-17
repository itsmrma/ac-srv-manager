#include <ac_srv/core/library/game_root.hpp>

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace ac_srv::core::library
{
    namespace fs = std::filesystem;

    namespace
    {
        constexpr std::string_view kAssettoCorsaAppId = "244210";

        bool is_dir(const fs::path& p)
        {
            std::error_code ec;
            return fs::is_directory(p, ec);
        }

        bool is_regular(const fs::path& p)
        {
            std::error_code ec;
            return fs::is_regular_file(p, ec);
        }

        std::size_t count_subdirectories(const fs::path& folder)
        {
            std::size_t count = 0;
            std::error_code ec;
            for (fs::directory_iterator it{folder, ec}, end; !ec && it != end; it.increment(ec))
            {
                if (it->is_directory(ec)) ++count;
            }
            return count;
        }

        std::optional<std::string> read_text(const fs::path& file)
        {
            std::ifstream in{file, std::ios::binary};
            if (!in) return std::nullopt;
            std::ostringstream text;
            text << in.rdbuf();
            return text.str();
        }

        fs::path utf8_path(const std::string& text)
        {
            return fs::path{std::u8string{text.begin(), text.end()}};
        }

        // Minimal Valve KeyValues (VDF/ACF) reader: calls on_pair(depth, key, value) for every
        // quoted key/value pair; nested blocks are entered with '{' and left with '}'.
        template <typename OnPair>
        void read_key_values(std::string_view text, OnPair on_pair)
        {
            int depth = 0;
            std::optional<std::string> pending_key;
            std::size_t i = 0;
            auto read_quoted = [&]() {
                std::string token;
                ++i; // opening quote
                while (i < text.size() && text[i] != '"')
                {
                    if (text[i] == '\\' && i + 1 < text.size()) ++i;
                    token += text[i++];
                }
                ++i; // closing quote
                return token;
            };

            while (i < text.size())
            {
                const char c = text[i];
                if (c == '"')
                {
                    auto token = read_quoted();
                    if (pending_key)
                    {
                        on_pair(depth, *pending_key, token);
                        pending_key.reset();
                    }
                    else
                    {
                        pending_key = std::move(token);
                    }
                }
                else if (c == '{' || c == '}')
                {
                    depth += c == '{' ? 1 : -1;
                    pending_key.reset();
                    ++i;
                }
                else if (c == '/' && i + 1 < text.size() && text[i + 1] == '/')
                {
                    while (i < text.size() && text[i] != '\n') ++i;
                }
                else
                {
                    ++i;
                }
            }
        }

        // Library folders listed by libraryfolders.vdf: "path" entries (current format) or
        // numeric keys with a path value (legacy format).
        std::vector<fs::path> library_folders_from_vdf(std::string_view vdf)
        {
            std::vector<fs::path> folders;
            read_key_values(vdf, [&](int depth, const std::string& key, const std::string& value) {
                const bool numeric = !key.empty() && std::ranges::all_of(key, [](char ch) { return ch >= '0' && ch <= '9'; });
                if ((depth == 2 && key == "path") || (depth == 1 && numeric))
                {
                    folders.push_back(utf8_path(value));
                }
            });
            return folders;
        }

        std::optional<std::string> manifest_install_dir(std::string_view acf)
        {
            std::optional<std::string> install_dir;
            read_key_values(acf, [&](int depth, const std::string& key, const std::string& value) {
                if (depth == 1 && key == "installdir") install_dir = value;
            });
            return install_dir;
        }

        // Case-insensitive identity for de-duplicating Windows paths.
        std::wstring path_identity(const fs::path& p)
        {
            std::error_code ec;
            auto normal = fs::weakly_canonical(p, ec);
            if (ec) normal = p.lexically_normal();
            auto text = normal.make_preferred().wstring();
            while (text.size() > 3 && text.back() == L'\\') text.pop_back();
            std::ranges::transform(text, text.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
            return text;
        }

        class RegistrySteamLocator final : public SteamLocator
        {
        public:
            std::vector<fs::path> steam_install_paths() const override
            {
                std::vector<fs::path> paths;
                for (const auto& [root, key, value] : {
                         std::tuple{HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"},
                         std::tuple{HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"},
                         std::tuple{HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath"},
                     })
                {
                    if (auto p = read(root, key, value)) paths.push_back(std::move(*p));
                }
                return paths;
            }

        private:
            static std::optional<fs::path> read(HKEY root, const wchar_t* key, const wchar_t* value)
            {
                DWORD size = 0;
                if (::RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS || size == 0)
                {
                    return std::nullopt;
                }
                std::wstring text(size / sizeof(wchar_t), L'\0');
                if (::RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, text.data(), &size) != ERROR_SUCCESS)
                {
                    return std::nullopt;
                }
                text.resize(::wcsnlen(text.c_str(), text.size()));
                if (text.empty()) return std::nullopt;
                return fs::path{text}.make_preferred();
            }
        };
    }

    GameRootInspection inspect_game_root(const fs::path& folder)
    {
        GameRootInspection inspection{.path = folder};
        const auto cars = folder / "content" / "cars";
        const auto tracks = folder / "content" / "tracks";
        inspection.has_content_folders = is_dir(cars) && is_dir(tracks);
        inspection.has_server_executable = is_regular(folder / "server" / "acServer.exe");
        if (inspection.has_content_folders)
        {
            inspection.car_count = count_subdirectories(cars);
            inspection.track_count = count_subdirectories(tracks);
        }
        return inspection;
    }

    std::unique_ptr<SteamLocator> make_registry_steam_locator()
    {
        return std::make_unique<RegistrySteamLocator>();
    }

    std::vector<GameRootInspection> detect_game_roots(const SteamLocator& steam)
    {
        // Steam installation folders are libraries themselves; libraryfolders.vdf adds the others.
        std::vector<fs::path> libraries;
        for (const auto& steam_path : steam.steam_install_paths())
        {
            libraries.push_back(steam_path);
            for (const auto* vdf : {"steamapps/libraryfolders.vdf", "config/libraryfolders.vdf"})
            {
                if (const auto text = read_text(steam_path / vdf))
                {
                    std::ranges::move(library_folders_from_vdf(*text), std::back_inserter(libraries));
                }
            }
        }

        std::vector<GameRootInspection> found;
        std::vector<std::wstring> seen;
        auto consider = [&](const fs::path& candidate) {
            if (!is_dir(candidate)) return;
            auto identity = path_identity(candidate);
            if (std::ranges::find(seen, identity) != seen.end()) return;
            seen.push_back(std::move(identity));
            found.push_back(inspect_game_root(candidate));
        };

        for (const auto& library : libraries)
        {
            const auto steamapps = library / "steamapps";
            const auto manifest = steamapps / ("appmanifest_" + std::string{kAssettoCorsaAppId} + ".acf");
            if (const auto acf = read_text(manifest))
            {
                if (const auto dir = manifest_install_dir(*acf); dir && !dir->empty())
                {
                    consider(steamapps / "common" / utf8_path(*dir));
                }
            }
            consider(steamapps / "common" / "assettocorsa");
        }
        return found;
    }
}
