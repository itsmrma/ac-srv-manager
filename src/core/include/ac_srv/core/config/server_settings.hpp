#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace ac_srv::core
{
    // General & Network settings: the server_cfg.ini [SERVER] keys for server identity,
    // access, networking, buffers and plugins. The UI builds its controls from this table;
    // values are edited in the rendered server_cfg.ini text, so every other key survives.

    enum class ServerSettingGroup
    {
        IdentityAccess,
        Network,
        Plugins,
    };

    enum class ServerSettingKind
    {
        Text,     // free text
        Password, // free text, shown masked
        Toggle,   // "0" or "1"
        Integer,  // decimal digits within [min, max]
        Endpoint, // empty, or "host:port" with port 1..65535
    };

    struct ServerSetting
    {
        std::string_view key; // [SERVER] key
        ServerSettingGroup group;
        ServerSettingKind kind;
        std::string_view default_value; // what acServer.exe uses when the key is absent
        std::int64_t min{};             // Integer only
        std::int64_t max{};             // Integer only
    };

    // The settings in display order, grouped.
    [[nodiscard]] std::span<const ServerSetting> server_settings() noexcept;

    // nullptr when the key is not a General & Network setting.
    [[nodiscard]] const ServerSetting* find_server_setting(std::string_view key) noexcept;

    [[nodiscard]] bool is_valid_server_setting(const ServerSetting& setting, std::string_view value);

    // The setting's value in server_cfg.ini [SERVER], or its default when the key is absent.
    [[nodiscard]] std::string server_setting_value(std::string_view server_cfg, std::string_view key);

    // server_cfg.ini with [SERVER] `key` set to `value`; nothing else changes.
    [[nodiscard]] std::string set_server_setting(std::string_view server_cfg, std::string_view key, std::string_view value);

    // File name of the Welcome Message in the Runtime Stage, relative to acServer.exe's
    // working directory.
    inline constexpr std::string_view kWelcomeMessageFile = "welcome_message.txt";

    // server_cfg.ini with WELCOME_MESSAGE pointing at kWelcomeMessageFile when the Welcome
    // Message has visible text, and empty otherwise.
    [[nodiscard]] std::string wire_welcome_message(std::string_view server_cfg, std::string_view welcome_message);
}
