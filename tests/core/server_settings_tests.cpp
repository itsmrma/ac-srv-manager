// General & Network settings of server_cfg.ini [SERVER]: which keys the UI edits, their
// acServer defaults and valid values, and lossless edits of the rendered file.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/server_settings.hpp>
#include <ac_srv/core/preset_store.hpp>

#include <string>
#include <vector>

using ac_srv::core::find_server_setting;
using ac_srv::core::is_valid_server_setting;
using ac_srv::core::server_setting_value;
using ac_srv::core::server_settings;
using ac_srv::core::ServerSettingGroup;
using ac_srv::core::set_server_setting;
using ac_srv::core::wire_welcome_message;

namespace
{
    bool valid(std::string_view key, std::string_view value)
    {
        const auto* setting = find_server_setting(key);
        REQUIRE(setting != nullptr);
        return is_valid_server_setting(*setting, value);
    }
}

TEST_CASE("General & Network settings cover identity, access, network, buffer and plugin keys", "[server-settings]")
{
    std::vector<std::string> identity, network, plugins;
    for (const auto& setting : server_settings())
    {
        auto& group = setting.group == ServerSettingGroup::IdentityAccess ? identity
                      : setting.group == ServerSettingGroup::Network      ? network
                                                                          : plugins;
        group.emplace_back(setting.key);
    }

    CHECK(identity == std::vector<std::string>{"NAME", "PASSWORD", "ADMIN_PASSWORD", "REGISTER_TO_LOBBY", "MAX_CLIENTS"});
    CHECK(network == std::vector<std::string>{"UDP_PORT", "TCP_PORT", "HTTP_PORT", "CLIENT_SEND_INTERVAL_HZ",
                                              "SEND_BUFFER_SIZE", "RECV_BUFFER_SIZE", "SLEEP_TIME", "NUM_THREADS", "MAX_BALLAST_KG"});
    CHECK(plugins == std::vector<std::string>{"AUTH_PLUGIN_ADDRESS", "UDP_PLUGIN_LOCAL_PORT", "UDP_PLUGIN_ADDRESS"});
    CHECK(find_server_setting("TRACK") == nullptr);
}

TEST_CASE("A setting reads its [SERVER] value, or the acServer default when the key is absent", "[server-settings]")
{
    constexpr auto cfg = "[SERVER]\nNAME=Friday Night\nUDP_PORT=9700\nPASSWORD=\n";

    CHECK(server_setting_value(cfg, "NAME") == "Friday Night");
    CHECK(server_setting_value(cfg, "UDP_PORT") == "9700");
    CHECK(server_setting_value(cfg, "PASSWORD").empty());
    CHECK(server_setting_value(cfg, "TCP_PORT") == "9600");
    CHECK(server_setting_value(cfg, "HTTP_PORT") == "8081");
    CHECK(server_setting_value(cfg, "CLIENT_SEND_INTERVAL_HZ") == "18");
    CHECK(server_setting_value(cfg, "SLEEP_TIME") == "1");
    CHECK(server_setting_value(cfg, "NUM_THREADS") == "2");
    CHECK(server_setting_value(cfg, "MAX_BALLAST_KG") == "0");
    CHECK(server_setting_value(cfg, "REGISTER_TO_LOBBY") == "1");
    CHECK(server_setting_value(cfg, "SEND_BUFFER_SIZE") == "0");
    CHECK(server_setting_value(cfg, "UDP_PLUGIN_LOCAL_PORT") == "0");
    CHECK(server_setting_value(cfg, "UDP_PLUGIN_ADDRESS").empty());
}

TEST_CASE("Setting values are validated per kind and range", "[server-settings]")
{
    CHECK(valid("UDP_PORT", "9600"));
    CHECK(valid("UDP_PORT", "65535"));
    CHECK_FALSE(valid("UDP_PORT", "0"));
    CHECK_FALSE(valid("UDP_PORT", "65536"));
    CHECK_FALSE(valid("UDP_PORT", "96OO"));
    CHECK_FALSE(valid("UDP_PORT", ""));
    CHECK(valid("UDP_PLUGIN_LOCAL_PORT", "0"));
    CHECK(valid("SEND_BUFFER_SIZE", "0"));
    CHECK_FALSE(valid("MAX_CLIENTS", "0"));
    CHECK(valid("MAX_CLIENTS", "24"));
    CHECK_FALSE(valid("CLIENT_SEND_INTERVAL_HZ", "61"));

    CHECK(valid("NUM_THREADS", "2"));
    CHECK_FALSE(valid("NUM_THREADS", "0"));
    CHECK_FALSE(valid("NUM_THREADS", "65"));
    CHECK(valid("MAX_BALLAST_KG", "0"));
    CHECK(valid("MAX_BALLAST_KG", "150"));
    CHECK_FALSE(valid("MAX_BALLAST_KG", "-5"));
    CHECK_FALSE(valid("MAX_BALLAST_KG", "1001"));

    CHECK(valid("REGISTER_TO_LOBBY", "0"));
    CHECK(valid("REGISTER_TO_LOBBY", "1"));
    CHECK_FALSE(valid("REGISTER_TO_LOBBY", "yes"));

    CHECK(valid("UDP_PLUGIN_ADDRESS", ""));
    CHECK(valid("UDP_PLUGIN_ADDRESS", "127.0.0.1:12000"));
    CHECK(valid("UDP_PLUGIN_ADDRESS", "plugins.example.com:11000"));
    CHECK_FALSE(valid("UDP_PLUGIN_ADDRESS", "127.0.0.1"));
    CHECK_FALSE(valid("UDP_PLUGIN_ADDRESS", ":12000"));
    CHECK_FALSE(valid("UDP_PLUGIN_ADDRESS", "127.0.0.1:99999"));

    CHECK(valid("NAME", "Any text at all"));
    CHECK(valid("PASSWORD", ""));
    CHECK(valid("AUTH_PLUGIN_ADDRESS", "auth.example.com:8080/kunos?"));
}

TEST_CASE("Editing a setting rewrites only its line and keeps unknown keys", "[server-settings]")
{
    constexpr auto cfg = "; my notes\n"
                         "[SERVER]\n"
                         "NAME=Old\n"
                         "CUSTOM_KEY=kept\n"
                         "\n"
                         "[WEATHER_0]\n"
                         "GRAPHICS=3_clear\n";

    auto edited = set_server_setting(cfg, "NAME", "New");
    edited = set_server_setting(edited, "UDP_PLUGIN_ADDRESS", "127.0.0.1:12000");

    CHECK(edited == "; my notes\n"
                    "[SERVER]\n"
                    "NAME=New\n"
                    "CUSTOM_KEY=kept\n"
                    "UDP_PLUGIN_ADDRESS=127.0.0.1:12000\n"
                    "\n"
                    "[WEATHER_0]\n"
                    "GRAPHICS=3_clear\n");
}

TEST_CASE("Every setting of a new Server Preset round-trips through the INI codec", "[server-settings]")
{
    const auto cfg = ac_srv::core::default_preset_config("Round Trip").server_cfg;
    for (const auto& setting : server_settings())
    {
        INFO(setting.key);
        const auto value = server_setting_value(cfg, setting.key);
        CHECK(is_valid_server_setting(setting, value));
        CHECK(set_server_setting(cfg, setting.key, value) == cfg);
    }
}

TEST_CASE("WELCOME_MESSAGE points at the staged welcome_message.txt only when there is a Welcome Message", "[server-settings]")
{
    constexpr auto cfg = "[SERVER]\nNAME=x\nWELCOME_MESSAGE=\n";

    const auto with_message = wire_welcome_message(cfg, "Welcome!\nBe nice.\n");
    CHECK(with_message == "[SERVER]\nNAME=x\nWELCOME_MESSAGE=welcome_message.txt\n");

    CHECK(wire_welcome_message(with_message, " \n\t") == cfg);
    CHECK(wire_welcome_message("[SERVER]\nNAME=x\n", "Hi") == "[SERVER]\nNAME=x\nWELCOME_MESSAGE=welcome_message.txt\n");
}
