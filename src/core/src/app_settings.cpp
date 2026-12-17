#include <ac_srv/core/app_settings.hpp>

#include "library/library_io.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <string_view>
#include <utility>

#include "util/files.hpp"

namespace ac_srv::core
{
    namespace
    {
        constexpr const char* kCloseActionKey = "close_action";

        constexpr std::array<std::pair<CloseAction, std::string_view>, 3> kCloseActions{{
            {CloseAction::Ask, "ask"},
            {CloseAction::MinimizeToTray, "minimize_to_tray"},
            {CloseAction::StopServersAndExit, "stop_servers_and_exit"},
        }};

        nlohmann::json read_settings(const std::filesystem::path& file)
        {
            const auto bytes = util::read_file(file);
            if (!bytes)
            {
                return nlohmann::json::object();
            }
            auto settings = nlohmann::json::parse(*bytes, nullptr, /*allow_exceptions*/ false);
            return settings.is_object() ? settings : nlohmann::json::object();
        }
    }

    AppSettings load_app_settings(const std::filesystem::path& file)
    {
        AppSettings settings;
        const auto json = read_settings(file);
        if (const auto it = json.find(kCloseActionKey); it != json.end() && it->is_string())
        {
            for (const auto& [action, name] : kCloseActions)
            {
                if (it->get_ref<const std::string&>() == name)
                {
                    settings.close_action = action;
                }
            }
        }
        return settings;
    }

    void save_app_settings(const std::filesystem::path& file, const AppSettings& settings)
    {
        auto json = read_settings(file); // keep unrelated keys
        for (const auto& [action, name] : kCloseActions)
        {
            if (action == settings.close_action)
            {
                json[kCloseActionKey] = std::string{name};
            }
        }
        library::detail::write_file_atomically(file, json.dump(2));
    }
}
