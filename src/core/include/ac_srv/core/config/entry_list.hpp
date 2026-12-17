#pragma once

#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ac_srv::core
{
    // One Entry Slot: a [CAR_n] section of entry_list.ini.
    struct EntrySlot
    {
        std::string model;             // MODEL: Car id
        std::string skin;              // SKIN: Skin id, empty for the car's default
        bool spectator_mode = false;   // SPECTATOR_MODE
        std::string driver_name;       // DRIVERNAME
        std::string team;              // TEAM
        std::vector<std::string> guids; // GUID: Steam64 GUIDs reserving the slot, ';'-separated
        int ballast = 0;               // BALLAST, kg
        int restrictor = 0;            // RESTRICTOR, %
        std::string fixed_setup;       // FIXED_SETUP: setup file the slot must use, empty for none
        // Keys the application does not model, in file order, carried with the slot.
        std::vector<std::pair<std::string, std::string>> extra;

        bool operator==(const EntrySlot&) const = default;
    };

    // The Entry List of entry_list.ini: [CAR_0], [CAR_1], ... up to the first missing number,
    // as acServer.exe reads it.
    [[nodiscard]] std::vector<EntrySlot> read_entry_list(std::string_view entry_list_ini);

    // entry_list.ini holding exactly `slots`, as [CAR_0] .. [CAR_n-1].
    // Writing back what read_entry_list() returned reproduces the text byte for byte. A slot that
    // keeps its position and value keeps its lines; a changed field rewrites only its own line;
    // sections of removed slots are dropped and new slots are appended as new sections.
    // Comments, blank lines and other sections stay where they are.
    [[nodiscard]] std::string write_entry_list(std::string_view entry_list_ini, std::span<const EntrySlot> slots);
}
