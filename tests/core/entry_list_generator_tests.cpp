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

    library::Car car(std::string id, std::vector<std::string> skins)
    {
        library::Car result{.id = std::move(id)};
        for (auto& skin : skins)
        {
            result.skins.push_back({.id = std::move(skin)});
        }
        return result;
    }

    Strings models(const std::vector<EntrySlot>& slots)
    {
        Strings result;
        for (const auto& slot : slots) result.push_back(slot.model);
        return result;
    }

    Strings skins(const std::vector<EntrySlot>& slots)
    {
        Strings result;
        for (const auto& slot : slots) result.push_back(slot.skin);
        return result;
    }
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

TEST_CASE("Generation fills the requested slots up to the Track Layout's pitbox capacity", "[generator]")
{
    const std::vector cars{car("abarth500", {"Bianco"})};

    SECTION("more slots than pitboxes are capped")
    {
        const auto generated = generate_entry_list({.slot_count = 30, .pitboxes = 24, .cars = cars});

        CHECK(generated.slots.size() == 24);
        CHECK(generated.capped_by_pitboxes);
    }

    SECTION("fewer slots than pitboxes are generated as requested")
    {
        const auto generated = generate_entry_list({.slot_count = 10, .pitboxes = 24, .cars = cars});

        CHECK(generated.slots.size() == 10);
        CHECK_FALSE(generated.capped_by_pitboxes);
    }

    SECTION("an unknown pitbox count does not cap")
    {
        CHECK(generate_entry_list({.slot_count = 30, .pitboxes = 0, .cars = cars}).slots.size() == 30);
    }

    SECTION("without cars there is nothing to generate")
    {
        CHECK(generate_entry_list({.slot_count = 10, .pitboxes = 24}).slots.empty());
    }
}

TEST_CASE("Generated slots share the chosen cars evenly, grouped by car", "[generator]")
{
    const auto generated = generate_entry_list(
        {.slot_count = 8, .pitboxes = 30, .cars = {car("bmw_m3_e30", {}), car("abarth500", {}), car("ks_audi_r8_lms", {})}});

    CHECK(models(generated.slots) == Strings{"bmw_m3_e30", "bmw_m3_e30", "bmw_m3_e30", "abarth500", "abarth500", "abarth500",
                                             "ks_audi_r8_lms", "ks_audi_r8_lms"});
}

TEST_CASE("Generated slots rotate through each car's skins", "[generator]")
{
    const auto generated = generate_entry_list(
        {.slot_count = 7, .pitboxes = 30, .cars = {car("abarth500", {"Bianco", "Nero"}), car("bmw_m3_e30", {}), }});

    CHECK(skins(generated.slots) == Strings{"Bianco", "Nero", "Bianco", "Nero", "", "", ""});
}

TEST_CASE("Reserved drivers are placed in the generated slots in order", "[generator]")
{
    const std::vector<ReservedDriver> drivers{{.name = "Mario Rossi", .team = "Scuderia Test", .guid = kGuid1},
                                              {.guid = kGuid2},
                                              {.name = "Left out", .guid = kGuid3}};

    const auto generated = generate_entry_list(
        {.slot_count = 3, .pitboxes = 2, .cars = {car("abarth500", {"Bianco"})}, .drivers = drivers});

    REQUIRE(generated.slots.size() == 2);
    CHECK(generated.slots[0] == EntrySlot{.model = "abarth500", .skin = "Bianco", .driver_name = "Mario Rossi", .team = "Scuderia Test", .guids = {kGuid1}});
    CHECK(generated.slots[1] == EntrySlot{.model = "abarth500", .skin = "Bianco", .guids = {kGuid2}});
    CHECK(generated.unplaced_drivers == 1);
}
