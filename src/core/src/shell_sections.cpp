#include <ac_srv/core/shell_sections.hpp>

#include <algorithm>
#include <array>

namespace ac_srv::core
{
    namespace
    {
        constexpr std::array kSections{
            ShellSectionInfo{ShellSection::Dashboard, "dashboard", "Nav_Dashboard"},
            ShellSectionInfo{ShellSection::Server, "server", "Nav_Server"},
            ShellSectionInfo{ShellSection::TrackAndCars, "track-cars", "Nav_TrackCars"},
            ShellSectionInfo{ShellSection::EntryList, "entry-list", "Nav_EntryList"},
            ShellSectionInfo{ShellSection::Sessions, "sessions", "Nav_Sessions"},
            ShellSectionInfo{ShellSection::Conditions, "conditions", "Nav_Conditions"},
            ShellSectionInfo{ShellSection::Rules, "rules", "Nav_Rules"},
            ShellSectionInfo{ShellSection::CspExtensions, "csp", "Nav_Csp"},
            ShellSectionInfo{ShellSection::RawIniDiff, "raw-ini", "Nav_RawIni"},
            ShellSectionInfo{ShellSection::LiveMonitor, "live-monitor", "Nav_LiveMonitor"},
        };
    }

    std::span<const ShellSectionInfo> shell_sections() noexcept
    {
        return kSections;
    }

    const ShellSectionInfo* find_shell_section(std::string_view tag) noexcept
    {
        const auto it = std::ranges::find(kSections, tag, &ShellSectionInfo::tag);
        return it == kSections.end() ? nullptr : &*it;
    }
}
