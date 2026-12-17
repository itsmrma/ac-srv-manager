#pragma once

#include <span>
#include <string_view>

namespace ac_srv::core
{
    // The workspace sections of the application shell, in navigation order.
    // Settings and the first-run setup wizard are not workspace sections.
    enum class ShellSection
    {
        Dashboard,
        Server,
        TrackAndCars,
        EntryList,
        Sessions,
        Conditions,
        Rules,
        CspExtensions,
        RawIniDiff,
        LiveMonitor,
    };

    struct ShellSectionInfo
    {
        ShellSection id;
        std::string_view tag;                // stable navigation tag
        std::string_view title_resource_key; // key of the title string in Strings/<lang>/Resources.resw
    };

    [[nodiscard]] std::span<const ShellSectionInfo> shell_sections() noexcept;

    // Returns nullptr when no workspace section has the given tag.
    [[nodiscard]] const ShellSectionInfo* find_shell_section(std::string_view tag) noexcept;
}
