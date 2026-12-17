#pragma once

#include <ac_srv/core/config/entry_list.hpp>
#include <ac_srv/core/library/mod_library.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // A driver an Entry Slot is reserved for.
    struct ReservedDriver
    {
        std::string name;
        std::string team;
        std::string guid; // Steam64 GUID

        bool operator==(const ReservedDriver&) const = default;
    };

    struct ReservedDriverImport
    {
        std::vector<ReservedDriver> drivers; // in input order, each GUID once
        std::vector<std::string> rejected;   // lines or GUID-list items without a valid Steam64 GUID
    };

    // Reserved drivers from pasted or loaded text, in either form:
    //  - a GUID list: Steam64 GUIDs separated by newlines and/or semicolons;
    //  - a CSV (comma or semicolon separated, "quoted" fields allowed). A header row naming the
    //    columns (name/driver, team, guid/steam id) maps them; without one, the field holding a
    //    Steam64 GUID is the GUID and the other fields are the name, then the team.
    // Rows or items without a valid Steam64 GUID are rejected; repeated GUIDs are imported once.
    [[nodiscard]] ReservedDriverImport parse_reserved_drivers(std::string_view text);

    // What the Entry List Auto-Generator builds.
    struct EntryListGeneration
    {
        std::size_t slot_count = 0;          // requested number of Entry Slots
        int pitboxes = 0;                    // pitbox count of the active Track Layout; 0 when unknown
        std::vector<library::Car> cars;      // chosen cars, in grid order
        std::vector<ReservedDriver> drivers; // reserved drivers, placed in the first slots in order
    };

    struct GeneratedEntryList
    {
        std::vector<EntrySlot> slots;
        bool capped_by_pitboxes = false; // fewer slots than requested: the layout has no more pitboxes
        std::size_t unplaced_drivers = 0; // reserved drivers left without a slot
    };

    // Entry Slots for min(slot_count, pitboxes) cars. The chosen cars share the slots evenly (the
    // first cars take one more when they do not divide exactly), grouped by car in the given
    // order; each car's slots rotate through its Skins in Mod Library order.
    [[nodiscard]] GeneratedEntryList generate_entry_list(const EntryListGeneration& request);
}
