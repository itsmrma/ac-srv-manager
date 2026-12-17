#include <ac_srv/core/library/game_root_settings.hpp>

#include <ac_srv/core/library/game_root.hpp>

#include "library_io.hpp"

#include <nlohmann/json.hpp>

#include "util/files.hpp"

namespace ac_srv::core::library
{
    namespace
    {
        constexpr const char* kGameRootKey = "game_root";

        nlohmann::json read_settings(const std::filesystem::path& settings_file)
        {
            const auto bytes = util::read_file(settings_file);
            if (!bytes) return nlohmann::json::object();
            auto settings = nlohmann::json::parse(*bytes, nullptr, /*allow_exceptions*/ false);
            return settings.is_object() ? settings : nlohmann::json::object();
        }
    }

    std::optional<std::filesystem::path> load_saved_game_root(const std::filesystem::path& settings_file)
    {
        const auto settings = read_settings(settings_file);
        const auto it = settings.find(kGameRootKey);
        if (it == settings.end() || !it->is_string() || it->get_ref<const std::string&>().empty()) return std::nullopt;
        return detail::from_utf8(it->get_ref<const std::string&>());
    }

    void save_game_root(const std::filesystem::path& settings_file, const std::filesystem::path& game_root)
    {
        auto settings = read_settings(settings_file); // keep unrelated keys
        settings[kGameRootKey] = detail::to_utf8(game_root);
        detail::write_file_atomically(settings_file, settings.dump(2));
    }

    bool game_root_setup_required(const std::filesystem::path& settings_file)
    {
        const auto saved = load_saved_game_root(settings_file);
        return !saved || !inspect_game_root(*saved).is_valid();
    }
}
