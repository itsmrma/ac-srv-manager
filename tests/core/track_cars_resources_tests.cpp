// The Track & Cars page builds its labels from these English strings; a missing key would
// show up blank in the app.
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

TEST_CASE("English resources define the Track & Cars page strings", "[track-cars][resources]")
{
    const auto resw = english_resources();
    for (const auto* key :
         {"TrackCars_Subtitle", "TrackCars_TrackHeader", "TrackCars_TrackSearch", "TrackCars_NoTrack",
          "TrackCars_Layout", "TrackCars_DefaultLayout", "TrackCars_Length", "TrackCars_Pitboxes", "TrackCars_Country",
          "TrackCars_LayoutCount", "TrackCars_TrackNotInstalled", "TrackCars_LayoutNotInstalled", "TrackCars_CarsHeader",
          "TrackCars_CarSearch", "TrackCars_AllBrands", "TrackCars_AllClasses", "TrackCars_AllTags", "TrackCars_CarCount",
          "TrackCars_SelectedCars", "TrackCars_NoSelectedCars", "TrackCars_CarNotInstalled", "TrackCars_Remove",
          "TrackCars_ChecksumAcd", "TrackCars_ChecksumFolder", "TrackCars_ChecksumMissing", "TrackCars_ChecksumAcd_Tip",
          "TrackCars_ChecksumFolder_Tip", "TrackCars_ChecksumMissing_Tip", "TrackCars_TyresHeader",
          "TrackCars_TyresDescription", "TrackCars_TyresNoCars", "TrackCars_TyresAll", "TrackCars_TyresRestricted",
          "TrackCars_TyreUnavailable", "TrackCars_MissingTitle", "TrackCars_MissingTrack", "TrackCars_MissingLayout",
          "TrackCars_MissingCars", "TrackCars_MissingTyres", "TrackCars_LibraryIndexing", "TrackCars_LibraryEmpty",
          "TrackCars_Unknown"})
    {
        INFO("missing key: " << key);
        CHECK(defines(resw, key));
    }
}
