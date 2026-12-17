// The Session Schedule, Weather & Grip and Realism & Rules pages load their English strings
// from the shipped .resw file; a missing key would show up blank in the app.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/realism_rules.hpp>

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

TEST_CASE("English resources define every Realism & Rules label, description and choice", "[rules][resources]")
{
    const auto resw = read_repo_file("src/app/Strings/en-US/Resources.resw");
    for (const auto& rule : ac_srv::core::realism_rules())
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

TEST_CASE("English resources define every string key the configuration pages use", "[sessions][weather][rules][resources]")
{
    const auto resw = read_repo_file("src/app/Strings/en-US/Resources.resw");
    const std::regex key_literal{"L\"((?:Sessions|Weather|Rules|Nav)_[A-Za-z_]+)\""};

    std::set<std::string> keys;
    for (const auto* page : {"src/app/SessionSchedulePage.xaml.cpp", "src/app/WeatherGripPage.xaml.cpp",
                             "src/app/RealismRulesPage.xaml.cpp"})
    {
        const auto source = read_repo_file(page);
        for (std::sregex_iterator it{source.begin(), source.end(), key_literal}, end; it != end; ++it)
        {
            keys.insert((*it)[1].str());
        }
    }

    CHECK(keys.size() > 50);
    for (const auto& key : keys)
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}
