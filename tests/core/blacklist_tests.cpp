// The Blacklist of a Server Preset (blacklist.txt): Steam64 GUID validation, add, search
// and remove.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/blacklist.hpp>

#include <string>
#include <vector>

using ac_srv::core::Blacklist;
using ac_srv::core::BlacklistAddResult;
using ac_srv::core::is_valid_steam64_guid;

TEST_CASE("A Steam64 GUID is a 17-digit individual Steam account ID", "[blacklist]")
{
    CHECK(is_valid_steam64_guid("76561197960287930"));
    CHECK(is_valid_steam64_guid("76561198000000001"));
    CHECK(is_valid_steam64_guid("76561202255233023")); // highest individual account

    CHECK_FALSE(is_valid_steam64_guid(""));
    CHECK_FALSE(is_valid_steam64_guid("7656119796028793"));   // 16 digits
    CHECK_FALSE(is_valid_steam64_guid("765611979602879301")); // 18 digits
    CHECK_FALSE(is_valid_steam64_guid("7656119796028793a"));
    CHECK_FALSE(is_valid_steam64_guid("12345678901234567"));  // 17 digits, not a Steam account
    CHECK_FALSE(is_valid_steam64_guid("76561197960265728"));  // account number 0
    CHECK_FALSE(is_valid_steam64_guid("76561202255233024"));  // past the individual range
    CHECK_FALSE(is_valid_steam64_guid(" 76561197960287930"));
}

TEST_CASE("A Blacklist lists one entry per line of blacklist.txt", "[blacklist]")
{
    const auto blacklist = Blacklist::parse("76561197960287930\r\n\r\n  76561198000000001 \nnot-a-guid\n");

    CHECK(blacklist.entries() == std::vector<std::string>{"76561197960287930", "76561198000000001", "not-a-guid"});
    CHECK(blacklist.render() == "76561197960287930\n76561198000000001\nnot-a-guid\n");
    CHECK(Blacklist::parse("").render().empty());
}

TEST_CASE("Only valid, new Steam64 GUIDs are added to the Blacklist", "[blacklist]")
{
    auto blacklist = Blacklist::parse("76561197960287930\n");

    CHECK(blacklist.add(" 76561198000000001 ") == BlacklistAddResult::Added);
    CHECK(blacklist.add("76561197960287930") == BlacklistAddResult::Duplicate);
    CHECK(blacklist.add("1234") == BlacklistAddResult::Invalid);
    CHECK(blacklist.render() == "76561197960287930\n76561198000000001\n");
}

TEST_CASE("Blacklist entries can be searched and removed", "[blacklist]")
{
    auto blacklist = Blacklist::parse("76561197960287930\n76561198000000001\n76561198000000002\n");

    CHECK(blacklist.search("0000000") == std::vector<std::string>{"76561198000000001", "76561198000000002"});
    CHECK(blacklist.search(" ").size() == 3);
    CHECK(blacklist.search("999").empty());

    CHECK(blacklist.remove("76561198000000001"));
    CHECK_FALSE(blacklist.remove("76561198000000001"));
    CHECK(blacklist.render() == "76561197960287930\n76561198000000002\n");
}
