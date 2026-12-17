#include <catch_amalgamated.hpp>

#include <ac_srv/core/shell_sections.hpp>

#include <set>
#include <string>
#include <vector>

TEST_CASE("Shell offers the ten planned workspace sections in navigation order", "[shell]")
{
    std::vector<std::string> tags;
    for (const auto& section : ac_srv::core::shell_sections())
    {
        tags.emplace_back(section.tag);
    }

    CHECK(tags == std::vector<std::string>{
                      "dashboard",
                      "server",
                      "track-cars",
                      "entry-list",
                      "sessions",
                      "conditions",
                      "rules",
                      "csp",
                      "raw-ini",
                      "live-monitor",
                  });
}

TEST_CASE("Every shell section has a distinct title resource key", "[shell]")
{
    std::set<std::string> keys;
    for (const auto& section : ac_srv::core::shell_sections())
    {
        REQUIRE_FALSE(section.title_resource_key.empty());
        keys.emplace(section.title_resource_key);
    }
    CHECK(keys.size() == ac_srv::core::shell_sections().size());
}

TEST_CASE("A shell section can be found by its navigation tag", "[shell]")
{
    const auto* entry_list = ac_srv::core::find_shell_section("entry-list");
    REQUIRE(entry_list != nullptr);
    CHECK(entry_list->id == ac_srv::core::ShellSection::EntryList);

    CHECK(ac_srv::core::find_shell_section("settings") == nullptr);
    CHECK(ac_srv::core::find_shell_section("") == nullptr);
}
