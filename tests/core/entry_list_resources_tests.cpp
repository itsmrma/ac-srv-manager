// The Entry List page and its Auto-Generator dialog build their labels from these English
// strings; a missing key would show up blank in the app.
#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

namespace
{
    std::string english_resources()
    {
        const auto path = std::filesystem::path{AC_SRV_REPO_ROOT} / "src" / "app" / "Strings" / "en-US" / "Resources.resw";
        std::ifstream in{path, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    bool defines(const std::string& resw, const std::string& key)
    {
        return std::regex_search(resw, std::regex{"<data name=\"" + key + "\"[^>]*>\\s*<value>([^<]+)</value>"});
    }
}

TEST_CASE("English resources define the Entry List page strings", "[entry-list][resources]")
{
    const auto resw = english_resources();
    for (const auto* key :
         {"EntryList_Subtitle", "EntryList_Add", "EntryList_Generate", "EntryList_SlotCount", "EntryList_Empty",
          "EntryList_NoSelection", "EntryList_SlotTitle", "EntryList_Car", "EntryList_NoCar", "EntryList_Skin",
          "EntryList_DefaultSkin", "EntryList_DriverName", "EntryList_Team", "EntryList_Guid", "EntryList_GuidPlaceholder",
          "EntryList_GuidInvalid", "EntryList_Ballast", "EntryList_Restrictor", "EntryList_Spectator", "EntryList_FixedSetup",
          "EntryList_FixedSetupPlaceholder", "EntryList_MoveUp", "EntryList_MoveDown", "EntryList_Duplicate",
          "EntryList_Remove", "EntryList_OpenSlot", "EntryList_CarNotInstalled", "EntryList_CarNotInCars",
          "EntryList_Capacity", "EntryList_Overflow", "EntryList_SpectatorBadge"})
    {
        INFO("missing key: " << key);
        CHECK(defines(resw, key));
    }
}

TEST_CASE("English resources define the Entry List Auto-Generator strings", "[entry-list][resources]")
{
    const auto resw = english_resources();
    for (const auto* key :
         {"EntryList_GeneratorTitle", "EntryList_GeneratorSlots", "EntryList_GeneratorCapacity",
          "EntryList_GeneratorNoLayout", "EntryList_GeneratorCars", "EntryList_GeneratorNoCars",
          "EntryList_GeneratorDrivers", "EntryList_GeneratorDriversPlaceholder", "EntryList_GeneratorLoadCsv",
          "EntryList_GeneratorDriverStatus", "EntryList_GeneratorRejected", "EntryList_GeneratorReplace",
          "EntryList_GeneratorRun", "EntryList_GeneratorPickerTitle", "EntryList_GeneratorFileError",
          "EntryList_Generated", "EntryList_GeneratedCapped", "EntryList_GeneratedUnplaced"})
    {
        INFO("missing key: " << key);
        CHECK(defines(resw, key));
    }
}
