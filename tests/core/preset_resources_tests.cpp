// The Server Preset UI (title bar, Dashboard, Raw INI & Diff) loads these English strings
// from the shipped .resw file; a missing key would show up blank in the app.
#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

TEST_CASE("English resources define the Server Preset UI strings", "[preset][resources]")
{
    const auto path = std::filesystem::path{AC_SRV_REPO_ROOT} / "src" / "app" / "Strings" / "en-US" / "Resources.resw";
    std::ifstream in{path, std::ios::binary};
    REQUIRE(in.good());
    std::ostringstream text;
    text << in.rdbuf();
    const auto resw = text.str();

    for (const auto* key : {"Preset_DefaultName", "Preset_Unsaved", "Preset_Save", "Preset_Revert", "Preset_RevertTooltip",
                            "Preset_SwitcherTooltip", "Preset_NamePlaceholder", "Dialog_Ok", "Dialog_Cancel",
                            "Dialog_ErrorTitle", "Dashboard_Subtitle", "Dashboard_Active", "Dashboard_New",
                            "Dashboard_Duplicate", "Dashboard_Rename", "Dashboard_Delete", "Dashboard_NewTitle",
                            "Dashboard_NewDefaultName", "Dashboard_DuplicateTitle", "Dashboard_CopyName",
                            "Dashboard_RenameTitle", "Dashboard_DeleteTitle", "Dashboard_DeleteMessage", "RawIni_Subtitle",
                            "RawIni_DiffHeader", "RawIni_NoChanges"})
    {
        INFO("missing key: " << key);
        CHECK(std::regex_search(resw, std::regex{std::string{"<data name=\""} + key + "\"[^>]*>\\s*<value>([^<]+)</value>"}));
    }
}
