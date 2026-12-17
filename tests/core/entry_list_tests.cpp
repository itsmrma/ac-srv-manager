// The Entry List of a Server Preset as stored in entry_list.ini: one [CAR_n] section per
// Entry Slot, read in slot order and written back without losing anything it does not change.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/entry_list.hpp>

#include <string>
#include <vector>

using namespace ac_srv::core;

namespace
{
    using Strings = std::vector<std::string>;

    // As written by the Kunos server manager, plus a FIXED_SETUP, a GUID list and a key
    // the application does not model.
    const std::string kKunosEntryList = "[CAR_0]\r\n"
                                        "MODEL=ks_ferrari_488_gt3\r\n"
                                        "SKIN=01_rosso_corsa\r\n"
                                        "SPECTATOR_MODE=0\r\n"
                                        "DRIVERNAME=Mario Rossi\r\n"
                                        "TEAM=Scuderia Test\r\n"
                                        "GUID=76561198000000001\r\n"
                                        "BALLAST=25\r\n"
                                        "RESTRICTOR=10\r\n"
                                        "FIXED_SETUP=race.ini\r\n"
                                        "\r\n"
                                        "[CAR_1]\r\n"
                                        "MODEL=abarth500\r\n"
                                        "SKIN=Bianco\r\n"
                                        "SPECTATOR_MODE=1\r\n"
                                        "DRIVERNAME=\r\n"
                                        "TEAM=\r\n"
                                        "GUID=76561198000000002;76561198000000003\r\n"
                                        "BALLAST=0\r\n"
                                        "RESTRICTOR=0\r\n"
                                        "AI=fixed\r\n";
}

TEST_CASE("Entry Slots are read from the [CAR_n] sections in slot order", "[config][entry-list]")
{
    const auto slots = read_entry_list(kKunosEntryList);

    REQUIRE(slots.size() == 2);
    CHECK(slots[0].model == "ks_ferrari_488_gt3");
    CHECK(slots[0].skin == "01_rosso_corsa");
    CHECK_FALSE(slots[0].spectator_mode);
    CHECK(slots[0].driver_name == "Mario Rossi");
    CHECK(slots[0].team == "Scuderia Test");
    CHECK(slots[0].guids == Strings{"76561198000000001"});
    CHECK(slots[0].ballast == 25);
    CHECK(slots[0].restrictor == 10);
    CHECK(slots[0].fixed_setup == "race.ini");

    CHECK(slots[1].model == "abarth500");
    CHECK(slots[1].spectator_mode);
    CHECK(slots[1].driver_name.empty());
    CHECK(slots[1].guids == Strings{"76561198000000002", "76561198000000003"});
    CHECK(slots[1].ballast == 0);
    CHECK(slots[1].fixed_setup.empty());
    CHECK(slots[1].extra == std::vector<std::pair<std::string, std::string>>{{"AI", "fixed"}});
}

TEST_CASE("Writing back an unchanged Entry List reproduces entry_list.ini", "[config][entry-list]")
{
    const std::string text = "\xEF\xBB\xBF; grid for Sunday\n"
                             "[CAR_0]\n"
                             "MODEL = ks_ferrari_488_gt3 \n"
                             "skin=01_rosso_corsa\n"
                             "BALLAST=050\n"
                             "GUID=76561198000000002 ; 76561198000000003\n"
                             "\n"
                             "[CAR_1]\n"
                             "MODEL=abarth500\n"
                             "; no skin yet\n"
                             "UNKNOWN=kept";

    CHECK(write_entry_list(text, read_entry_list(text)) == text);
    CHECK(write_entry_list(kKunosEntryList, read_entry_list(kKunosEntryList)) == kKunosEntryList);
}

TEST_CASE("Editing a field rewrites only its own line", "[config][entry-list]")
{
    auto slots = read_entry_list(kKunosEntryList);
    slots[1].driver_name = "Luigi Verdi";
    slots[1].guids = {"76561198000000004"};
    slots[1].ballast = 15;
    slots[0].fixed_setup.clear();

    CHECK(write_entry_list(kKunosEntryList, slots) == "[CAR_0]\r\n"
                                                      "MODEL=ks_ferrari_488_gt3\r\n"
                                                      "SKIN=01_rosso_corsa\r\n"
                                                      "SPECTATOR_MODE=0\r\n"
                                                      "DRIVERNAME=Mario Rossi\r\n"
                                                      "TEAM=Scuderia Test\r\n"
                                                      "GUID=76561198000000001\r\n"
                                                      "BALLAST=25\r\n"
                                                      "RESTRICTOR=10\r\n"
                                                      "FIXED_SETUP=\r\n"
                                                      "\r\n"
                                                      "[CAR_1]\r\n"
                                                      "MODEL=abarth500\r\n"
                                                      "SKIN=Bianco\r\n"
                                                      "SPECTATOR_MODE=1\r\n"
                                                      "DRIVERNAME=Luigi Verdi\r\n"
                                                      "TEAM=\r\n"
                                                      "GUID=76561198000000004\r\n"
                                                      "BALLAST=15\r\n"
                                                      "RESTRICTOR=0\r\n"
                                                      "AI=fixed\r\n");
}

TEST_CASE("A field set on a slot that lacks its key is added to the slot's section", "[config][entry-list]")
{
    const std::string text = "[CAR_0]\nMODEL=abarth500\n\n[CAR_1]\nMODEL=bmw_m3_e30\n";
    auto slots = read_entry_list(text);
    slots[0].restrictor = 20;
    slots[0].spectator_mode = true;

    CHECK(write_entry_list(text, slots) == "[CAR_0]\nMODEL=abarth500\nSPECTATOR_MODE=1\nRESTRICTOR=20\n\n[CAR_1]\nMODEL=bmw_m3_e30\n");
}

TEST_CASE("Slots added to an empty Entry List are written as Kunos [CAR_n] sections", "[config][entry-list]")
{
    const std::vector<EntrySlot> slots{
        {.model = "abarth500", .skin = "Bianco"},
        {.model = "ks_ferrari_488_gt3",
         .skin = "01_rosso_corsa",
         .spectator_mode = true,
         .driver_name = "Mario Rossi",
         .team = "Scuderia Test",
         .guids = {"76561198000000001", "76561198000000002"},
         .ballast = 30,
         .restrictor = 5,
         .fixed_setup = "race.ini"},
    };

    const auto text = write_entry_list("", slots);

    CHECK(text == "[CAR_0]\n"
                  "MODEL=abarth500\n"
                  "SKIN=Bianco\n"
                  "SPECTATOR_MODE=0\n"
                  "DRIVERNAME=\n"
                  "TEAM=\n"
                  "GUID=\n"
                  "BALLAST=0\n"
                  "RESTRICTOR=0\n"
                  "\n"
                  "[CAR_1]\n"
                  "MODEL=ks_ferrari_488_gt3\n"
                  "SKIN=01_rosso_corsa\n"
                  "SPECTATOR_MODE=1\n"
                  "DRIVERNAME=Mario Rossi\n"
                  "TEAM=Scuderia Test\n"
                  "GUID=76561198000000001;76561198000000002\n"
                  "BALLAST=30\n"
                  "RESTRICTOR=5\n"
                  "FIXED_SETUP=race.ini\n");
    CHECK(read_entry_list(text) == slots);
}

TEST_CASE("Removing, reordering and duplicating slots keeps [CAR_n] numbered from 0", "[config][entry-list]")
{
    const auto original = read_entry_list(kKunosEntryList);

    SECTION("removing the first slot moves the second into [CAR_0]")
    {
        const std::vector<EntrySlot> slots{original[1]};
        const auto text = write_entry_list(kKunosEntryList, slots);

        CHECK(read_entry_list(text) == slots);
        CHECK(text.find("[CAR_1]") == std::string::npos);
        CHECK(text.find("AI=fixed") != std::string::npos);
    }

    SECTION("removing every slot leaves no [CAR_n] section")
    {
        const auto text = write_entry_list("; header\n" + kKunosEntryList, std::vector<EntrySlot>{});

        CHECK(read_entry_list(text).empty());
        CHECK(text == "; header\n");
    }

    SECTION("swapping two slots swaps their values and carried keys")
    {
        const std::vector<EntrySlot> slots{original[1], original[0]};
        const auto text = write_entry_list(kKunosEntryList, slots);

        CHECK(read_entry_list(text) == slots);
        CHECK(read_entry_list(write_entry_list(text, original)) == original);
    }

    SECTION("a duplicated slot is appended as a new section")
    {
        const std::vector<EntrySlot> slots{original[0], original[1], original[1]};
        const auto text = write_entry_list(kKunosEntryList, slots);

        CHECK(text.starts_with(kKunosEntryList));
        CHECK(read_entry_list(text) == slots);
    }
}

TEST_CASE("Sections after a gap in the numbering are not Entry Slots", "[config][entry-list]")
{
    const auto slots = read_entry_list("[CAR_0]\nMODEL=abarth500\n[CAR_2]\nMODEL=bmw_m3_e30\n[SETTINGS]\nX=1\n");

    REQUIRE(slots.size() == 1);
    CHECK(slots[0].model == "abarth500");
}
