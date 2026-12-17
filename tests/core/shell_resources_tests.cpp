// Verifies the English UI string resources shipped with the WinUI shell cover
// every key the shell asks for. Reads the real .resw file from the repository.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/shell_sections.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

namespace
{
    std::string read_english_resources()
    {
        const auto path = std::filesystem::path{AC_SRV_REPO_ROOT} / "src" / "app" / "Strings" / "en-US" / "Resources.resw";
        std::ifstream in{path, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    // True when the .resw defines <data name="key"> with a non-empty <value>.
    bool defines_string(const std::string& resw, const std::string& key)
    {
        const std::regex entry{"<data name=\"" + key + "\"[^>]*>\\s*<value>([^<]+)</value>"};
        return std::regex_search(resw, entry);
    }
}

TEST_CASE("English resources define a title for every shell section", "[shell][resources]")
{
    const auto resw = read_english_resources();
    for (const auto& section : ac_srv::core::shell_sections())
    {
        INFO("missing key: " << section.title_resource_key);
        CHECK(defines_string(resw, std::string{section.title_resource_key}));
    }
}

TEST_CASE("English resources define the shell chrome strings", "[shell][resources]")
{
    const auto resw = read_english_resources();
    for (const auto* key : {"AppDisplayName", "Nav_Settings", "Settings_Title", "Placeholder_ComingSoon"})
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}
