// The Server Instance controls, the Live Console page, the System Tray menu and the close
// confirmation load their English strings from the shipped .resw file; a missing key would show
// up blank in the app.
#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

namespace
{
    std::string read_resw()
    {
        std::ifstream in{std::filesystem::path{AC_SRV_REPO_ROOT} / "src/app/Strings/en-US/Resources.resw", std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    std::string string_value(const std::string& resw, std::string_view key)
    {
        const std::regex entry{"<data name=\"" + std::string{key} + "\"[^>]*>\\s*<value>([^<]+)</value>"};
        std::smatch match;
        return std::regex_search(resw, match, entry) ? match[1].str() : std::string{};
    }
}

TEST_CASE("English resources define every Server Runtime, Console Stream and System Tray string", "[runtime][resources]")
{
    const auto resw = read_resw();
    for (const auto* key : {
             "Runtime_Start", "Runtime_Stop", "Runtime_Restart", "Runtime_StatusStopped", "Runtime_StatusRunning",
             "Runtime_StatusError", "Runtime_StatusBusy", "Runtime_NoneRunning", "Runtime_OneRunning", "Runtime_ManyRunning",
             "Runtime_NoGameRoot", "Runtime_BlockedTitle", "Runtime_BlockedMessage", "Runtime_WarningsTitle",
             "Runtime_WarningsMessage", "Runtime_StartAnyway", "Runtime_StartFailed",
             "Console_Subtitle", "Console_InstancePicker", "Console_RunningPreset", "Console_StageFolder",
             "Console_SearchPlaceholder", "Console_Info", "Console_Warnings", "Console_Errors", "Console_AutoScroll",
             "Console_AutoScrollTooltip", "Console_Copy", "Console_CopyTooltip", "Console_Save", "Console_SaveTooltip",
             "Console_SaveTitle", "Console_SaveFailed", "Console_Empty", "Console_NoMatches", "Console_Footer", "Console_SeverityInfo",
             "Console_SeverityWarning", "Console_SeverityError",
             "Tray_Open", "Tray_StopAll", "Tray_Exit",
             "Live_Header", "Live_NoServer", "Live_WaitingUdp", "Live_Drivers", "Live_Chat", "Live_NoDrivers", "Live_NoChat",
             "Live_ChatPlaceholder", "Live_Send", "Live_NextSession", "Live_RestartSession", "Live_Kick", "Live_Ban",
             "Live_BanTitle", "Live_BanMessage", "Live_BanNoGuid", "Live_HealthHealthy", "Live_HealthUnreachable",
             "Live_HealthUnknown", "Live_Drivers_Count", "Live_Laps", "Live_Best", "Live_Last", "Live_Server",
             "Close_Title", "Close_Message", "Close_Remember", "Close_Minimize", "Close_StopAndExit",
             "Settings_CloseAction", "Settings_CloseActionHint", "Settings_CloseAsk", "Settings_CloseMinimize", "Settings_CloseStop",
         })
    {
        INFO(key);
        CHECK(!string_value(resw, key).empty());
    }
}

TEST_CASE("Runtime strings with arguments carry their placeholders", "[runtime][resources]")
{
    const auto resw = read_resw();
    for (const auto* key : {"Runtime_ManyRunning", "Runtime_StartFailed", "Console_RunningPreset", "Console_StageFolder",
                            "Console_SaveFailed", "Close_Message"})
    {
        INFO(key);
        CHECK(string_value(resw, key).find("{0}") != std::string::npos);
    }
    const auto footer = string_value(resw, "Console_Footer");
    CHECK(footer.find("{0}") != std::string::npos);
    CHECK(footer.find("{1}") != std::string::npos);
}
