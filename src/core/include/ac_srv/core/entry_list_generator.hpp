#pragma once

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
}
