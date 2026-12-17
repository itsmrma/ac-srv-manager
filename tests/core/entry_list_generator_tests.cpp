// The Entry List Auto-Generator: reserved drivers imported from CSV or GUID lists, and
// Entry Slots generated up to the Track Layout's pitbox capacity.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/entry_list_generator.hpp>

#include <string>
#include <vector>

using namespace ac_srv::core;

namespace
{
    using Strings = std::vector<std::string>;

    constexpr auto kGuid1 = "76561198000000001";
    constexpr auto kGuid2 = "76561198000000002";
    constexpr auto kGuid3 = "76561198000000003";
}

TEST_CASE("A GUID list separated by newlines or semicolons imports one driver per GUID", "[generator][drivers]")
{
    const auto imported = parse_reserved_drivers("76561198000000001\r\n"
                                                 " 76561198000000002 ;76561198000000003;\n"
                                                 "\n"
                                                 "1234\n"
                                                 "76561198000000001\n");

    REQUIRE(imported.drivers.size() == 3);
    CHECK(imported.drivers[0] == ReservedDriver{.guid = kGuid1});
    CHECK(imported.drivers[1] == ReservedDriver{.guid = kGuid2});
    CHECK(imported.drivers[2] == ReservedDriver{.guid = kGuid3});
    CHECK(imported.rejected == Strings{"1234"});
}

TEST_CASE("A CSV with a header row maps its name, team and GUID columns", "[generator][drivers]")
{
    const auto imported = parse_reserved_drivers("Team,Steam64,Driver Name\n"
                                                 "Scuderia Test,76561198000000001,Mario Rossi\n"
                                                 "\"Rossi, Verdi & Co\",76561198000000002,\"Luigi \"\"Gigi\"\" Verdi\"\n"
                                                 "No GUID team,,Nobody\n");

    REQUIRE(imported.drivers.size() == 2);
    CHECK(imported.drivers[0] == ReservedDriver{.name = "Mario Rossi", .team = "Scuderia Test", .guid = kGuid1});
    CHECK(imported.drivers[1] == ReservedDriver{.name = "Luigi \"Gigi\" Verdi", .team = "Rossi, Verdi & Co", .guid = kGuid2});
    CHECK(imported.rejected == Strings{"No GUID team,,Nobody"});
}

TEST_CASE("A CSV without a header takes the GUID from the column holding one, then name and team", "[generator][drivers]")
{
    SECTION("comma separated")
    {
        const auto imported = parse_reserved_drivers("Mario Rossi,Scuderia Test,76561198000000001\n"
                                                     "76561198000000002,Luigi Verdi\n");

        REQUIRE(imported.drivers.size() == 2);
        CHECK(imported.drivers[0] == ReservedDriver{.name = "Mario Rossi", .team = "Scuderia Test", .guid = kGuid1});
        CHECK(imported.drivers[1] == ReservedDriver{.name = "Luigi Verdi", .guid = kGuid2});
        CHECK(imported.rejected.empty());
    }

    SECTION("semicolon separated, as spreadsheets export it in many locales")
    {
        const auto imported = parse_reserved_drivers("Mario Rossi;Scuderia Test;76561198000000001\r\n");

        REQUIRE(imported.drivers.size() == 1);
        CHECK(imported.drivers[0] == ReservedDriver{.name = "Mario Rossi", .team = "Scuderia Test", .guid = kGuid1});
    }
}
