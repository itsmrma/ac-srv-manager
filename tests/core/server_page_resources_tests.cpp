// The Server page (General & Network settings, Welcome Message, Blacklist, Join Link) builds
// its labels from these English strings; a missing key would show up blank in the app.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/server_settings.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    std::string english_resources()
    {
        const auto path = std::filesystem::path{AC_SRV_REPO_ROOT} / "src" / "app" / "Strings" / "en-US" / "Resources.resw";
        std::ifstream in{path, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    bool defines(const std::string& resw, const std::string& key)
    {
        return std::regex_search(resw, std::regex{"<data name=\"" + key + "\"[^>]*>\\s*<value>([^<]+)</value>"});
    }
}

TEST_CASE("English resources label and describe every General & Network setting", "[server-settings][resources]")
{
    const auto resw = english_resources();
    for (const auto& setting : ac_srv::core::server_settings())
    {
        const auto key = "Server_" + std::string{setting.key};
        INFO("missing key: " << key);
        CHECK(defines(resw, key));
        CHECK(defines(resw, key + "_Description"));
    }
}

TEST_CASE("English resources define the Server page strings", "[server-settings][resources]")
{
    const auto resw = english_resources();
    for (const auto* key :
         {"Server_Subtitle", "Server_Group_IdentityAccess", "Server_Group_Network", "Server_Group_Plugins",
          "Server_InvalidEndpoint", "Welcome_Header", "Welcome_Description", "Welcome_Placeholder", "Blacklist_Header",
          "Blacklist_Description", "Blacklist_GuidPlaceholder", "Blacklist_Add", "Blacklist_SearchPlaceholder",
          "Blacklist_Remove", "Blacklist_Invalid", "Blacklist_Duplicate", "Blacklist_InvalidEntry", "Blacklist_Empty",
          "Blacklist_Count", "JoinLink_Header", "JoinLink_Description", "JoinLink_Address", "JoinLink_AddressPlaceholder",
          "JoinLink_LookUpPublicIp", "JoinLink_PublicIpNote", "JoinLink_PublicIpFailed", "JoinLink_IncludePassword",
          "JoinLink_Link", "JoinLink_Copy", "JoinLink_Copied", "JoinLink_GameAddress", "JoinLink_HttpAddress",
          "JoinLink_NeedsAddress"})
    {
        INFO("missing key: " << key);
        CHECK(defines(resw, key));
    }
}
