#include <ac_srv/core/config/server_settings.hpp>

#include <ac_srv/core/config/ini_document.hpp>

#include <algorithm>
#include <array>
#include <charconv>

#include "util/strings.hpp"

namespace ac_srv::core
{
    namespace
    {
        using enum ServerSettingGroup;
        using enum ServerSettingKind;

        constexpr std::int64_t kMaxPort = 65535;
        constexpr std::int64_t kMaxBuffer = 2147483647;

        constexpr std::array kSettings{
            ServerSetting{"NAME", IdentityAccess, Text, "", 0, 0},
            ServerSetting{"PASSWORD", IdentityAccess, Password, "", 0, 0},
            ServerSetting{"ADMIN_PASSWORD", IdentityAccess, Password, "", 0, 0},
            ServerSetting{"REGISTER_TO_LOBBY", IdentityAccess, Toggle, "1", 0, 0},
            ServerSetting{"MAX_CLIENTS", IdentityAccess, Integer, "18", 1, 255},
            ServerSetting{"UDP_PORT", Network, Integer, "9600", 1, kMaxPort},
            ServerSetting{"TCP_PORT", Network, Integer, "9600", 1, kMaxPort},
            ServerSetting{"HTTP_PORT", Network, Integer, "8081", 1, kMaxPort},
            ServerSetting{"CLIENT_SEND_INTERVAL_HZ", Network, Integer, "18", 1, 60},
            ServerSetting{"SEND_BUFFER_SIZE", Network, Integer, "0", 0, kMaxBuffer},
            ServerSetting{"RECV_BUFFER_SIZE", Network, Integer, "0", 0, kMaxBuffer},
            ServerSetting{"SLEEP_TIME", Network, Integer, "1", 0, 1000},
            ServerSetting{"NUM_THREADS", Network, Integer, "2", 1, 64},
            ServerSetting{"MAX_BALLAST_KG", Network, Integer, "0", 0, 1000},
            ServerSetting{"AUTH_PLUGIN_ADDRESS", Plugins, Text, "", 0, 0},
            ServerSetting{"UDP_PLUGIN_LOCAL_PORT", Plugins, Integer, "0", 0, kMaxPort},
            ServerSetting{"UDP_PLUGIN_ADDRESS", Plugins, Endpoint, "", 0, 0},
        };

        constexpr std::string_view kServerSection = "SERVER";

        bool is_integer_in(std::string_view text, std::int64_t min, std::int64_t max)
        {
            if (text.empty() || !std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; }))
            {
                return false;
            }
            const auto value = util::parse_integer<std::int64_t>(text);
            return value && *value >= min && *value <= max;
        }

        bool is_endpoint(std::string_view text)
        {
            const auto colon = text.rfind(':');
            if (colon == std::string_view::npos || colon == 0)
            {
                return false;
            }
            const auto host = text.substr(0, colon);
            return std::ranges::none_of(host, [](char c) { return c == ' ' || c == '\t'; }) &&
                   is_integer_in(text.substr(colon + 1), 1, kMaxPort);
        }
    }

    std::span<const ServerSetting> server_settings() noexcept
    {
        return kSettings;
    }

    const ServerSetting* find_server_setting(std::string_view key) noexcept
    {
        const auto it = std::ranges::find(kSettings, key, &ServerSetting::key);
        return it == kSettings.end() ? nullptr : &*it;
    }

    bool is_valid_server_setting(const ServerSetting& setting, std::string_view value)
    {
        switch (setting.kind)
        {
        case Text:
        case Password:
            return true;
        case Toggle:
            return value == "0" || value == "1";
        case Integer:
            return is_integer_in(value, setting.min, setting.max);
        case Endpoint:
            return value.empty() || is_endpoint(value);
        }
        return false;
    }

    std::string server_setting_value(std::string_view server_cfg, std::string_view key)
    {
        if (auto value = IniDocument::parse(server_cfg).get(kServerSection, key))
        {
            return *std::move(value);
        }
        const auto* setting = find_server_setting(key);
        return setting ? std::string{setting->default_value} : std::string{};
    }

    std::string set_server_setting(std::string_view server_cfg, std::string_view key, std::string_view value)
    {
        auto doc = IniDocument::parse(server_cfg);
        doc.set(kServerSection, key, value);
        return doc.render();
    }

    std::string wire_welcome_message(std::string_view server_cfg, std::string_view welcome_message)
    {
        const bool has_text = welcome_message.find_first_not_of(" \t\r\n") != std::string_view::npos;
        return set_server_setting(server_cfg, "WELCOME_MESSAGE", has_text ? kWelcomeMessageFile : std::string_view{});
    }
}
