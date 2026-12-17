// Verifies the English UI strings used by the Game Root setup wizard, the Settings
// Game Root section and the title-bar Library Refresh exist (a missing key fails at runtime).
#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

namespace
{
    std::string read_resources()
    {
        const auto path = std::filesystem::path{AC_SRV_REPO_ROOT} / "src" / "app" / "Strings" / "en-US" / "Resources.resw";
        std::ifstream in{path, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }
}

TEST_CASE("English resources define the Mod Library and Game Root setup strings", "[library][resources]")
{
    const auto resw = read_resources();
    for (const auto* key : {
             "Library_Refresh", "Library_FullRescan", "Library_RefreshTooltip", "Library_FullRescanTooltip",
             "Library_Status", "Library_Scanning", "Library_ScanningProgress", "Library_NoGameRoot",
             "Library_LastRefresh", "Library_RefreshFailed", "Library_Summary", "Library_Diagnostics",
             "Setup_Title", "Setup_Intro", "Setup_DetectedHeader", "Setup_NoneDetected", "Setup_DetectAgain",
             "Setup_ManualHeader", "Setup_PathPlaceholder", "Setup_Browse", "Setup_Continue",
             "GameRoot_PickerTitle", "GameRoot_Contents", "GameRoot_Valid", "GameRoot_MissingContent",
             "GameRoot_MissingServer", "GameRoot_ValidTitle", "GameRoot_InvalidTitle",
             "Settings_GameRootHeader", "Settings_GameRootDescription", "Settings_GameRootChange",
             "Settings_GameRootDetect", "Settings_GameRootNoneDetected", "Settings_GameRootSaveFailed",
         })
    {
        INFO("missing key: " << key);
        const std::regex entry{std::string{"<data name=\""} + key + "\"[^>]*>\\s*<value>([^<]+)</value>"};
        CHECK(std::regex_search(resw, entry));
    }
}
