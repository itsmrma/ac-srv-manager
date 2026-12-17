// The CSP Extensions page loads its English strings from the shipped .resw file; a missing key
// would show up blank in the app.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/csp_extensions.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>

namespace
{
    std::string read_repo_file(const std::filesystem::path& relative)
    {
        std::ifstream in{std::filesystem::path{AC_SRV_REPO_ROOT} / relative, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    bool defines_string(const std::string& resw, std::string_view key)
    {
        const std::regex entry{"<data name=\"" + std::string{key} + "\"[^>]*>\\s*<value>([^<]+)</value>"};
        return std::regex_search(resw, entry);
    }
}

TEST_CASE("English resources define every structured CSP rule label, description and choice", "[csp][resources]")
{
    const auto resw = read_repo_file("src/app/Strings/en-US/Resources.resw");
    for (const auto& rule : ac_srv::core::csp_rules())
    {
        for (const auto key : {rule.label_resource_key, rule.description_resource_key})
        {
            INFO("missing key: " << key);
            CHECK(defines_string(resw, key));
        }
        for (const auto& choice : rule.choices)
        {
            INFO("missing key: " << choice.label_resource_key);
            CHECK(defines_string(resw, choice.label_resource_key));
        }
    }
}

TEST_CASE("English resources define every string key the CSP Extensions page uses", "[csp][resources]")
{
    const auto resw = read_repo_file("src/app/Strings/en-US/Resources.resw");
    const auto source = read_repo_file("src/app/CspPage.xaml.cpp");
    const std::regex key_literal{"L\"((?:Csp|Nav)_[A-Za-z_]+)\""};

    std::set<std::string> keys;
    for (std::sregex_iterator it{source.begin(), source.end(), key_literal}, end; it != end; ++it)
    {
        keys.insert((*it)[1].str());
    }

    CHECK(keys.size() > 30);
    for (const auto& key : keys)
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}
