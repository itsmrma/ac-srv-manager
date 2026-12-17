#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/config/mod_download_links.hpp>
#include <ac_srv/core/preset_store.hpp>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

using ac_srv::core::ContentSelection;
using ac_srv::core::ModContentKind;
using ac_srv::core::ModDownloadLink;

namespace
{
    ContentSelection selection()
    {
        return {"rt_suzuka", "", {"bmw_m3_e30", "rss_formula_hybrid_2021", "ks_mazda_mx5_cup"}, {}};
    }

    // cm_content/content.json as the AC Server Wrapper documents it: cars keyed by id, a single
    // track object, "url" or "file" per item, optional "version", skins and weather.
    const std::string kWrapperContent = R"({
  "cars": {
    "rss_formula_hybrid_2021": {
      "version": "1.4",
      "url": "https://example.com/rss_fh_2021.zip",
      "skins": {
        "team_red": { "file": "team_red.zip" }
      }
    },
    "old_car": { "url": "https://example.com/old.zip" }
  },
  "weather": {
    "sol_01_clear": { "file": "sol.zip" }
  },
  "track": { "url": "https://example.com/suzuka.zip" }
})";
}

TEST_CASE("Mod Download Links list the Track and every Car of the preset", "[mod-links]")
{
    const auto links = ac_srv::core::read_mod_download_links(kWrapperContent, selection());

    CHECK(links == std::vector<ModDownloadLink>{
                       {ModContentKind::Track, "rt_suzuka", "https://example.com/suzuka.zip", ""},
                       {ModContentKind::Car, "bmw_m3_e30", "", ""},
                       {ModContentKind::Car, "rss_formula_hybrid_2021", "https://example.com/rss_fh_2021.zip", "1.4"},
                       {ModContentKind::Car, "ks_mazda_mx5_cup", "", ""},
                   });

    // No links yet, or a content.json that does not parse: every item listed without a URL.
    CHECK(ac_srv::core::read_mod_download_links("", selection()).size() == 4);
    CHECK(ac_srv::core::read_mod_download_links("{ not json", selection())[2].url.empty());
}

TEST_CASE("Mod Download Links serialize to Content Manager content.json", "[mod-links]")
{
    const std::vector<ModDownloadLink> links{
        {ModContentKind::Track, "rt_suzuka", "https://example.com/suzuka.zip", "2.0"},
        {ModContentKind::Car, "bmw_m3_e30", "https://example.com/bmw.zip", ""},
        {ModContentKind::Car, "ks_mazda_mx5_cup", "", ""},
    };

    CHECK(ac_srv::core::write_mod_download_links("", links) == R"({
  "cars": {
    "bmw_m3_e30": {
      "url": "https://example.com/bmw.zip"
    }
  },
  "track": {
    "id": "rt_suzuka",
    "version": "2.0",
    "url": "https://example.com/suzuka.zip"
  }
}
)");

    // Nothing to link: no file at all.
    CHECK(ac_srv::core::write_mod_download_links("", std::vector<ModDownloadLink>{{ModContentKind::Car, "bmw_m3_e30", "", ""}}).empty());
}

TEST_CASE("Writing Mod Download Links keeps files, skins, weather and other cars", "[mod-links]")
{
    const std::vector<ModDownloadLink> links{
        {ModContentKind::Car, "rss_formula_hybrid_2021", "https://mirror.example.org/rss.7z", "1.5"},
        {ModContentKind::Car, "bmw_m3_e30", "", ""},
    };
    const auto written = ac_srv::core::write_mod_download_links(kWrapperContent, links);

    CHECK(written == R"({
  "cars": {
    "rss_formula_hybrid_2021": {
      "version": "1.5",
      "url": "https://mirror.example.org/rss.7z",
      "skins": {
        "team_red": {
          "file": "team_red.zip"
        }
      }
    },
    "old_car": {
      "url": "https://example.com/old.zip"
    }
  },
  "weather": {
    "sol_01_clear": {
      "file": "sol.zip"
    }
  },
  "track": {
    "url": "https://example.com/suzuka.zip"
  }
}
)");

    // Clearing a link removes it, and an entry left empty disappears.
    const auto cleared = ac_srv::core::write_mod_download_links(
        written, std::vector<ModDownloadLink>{{ModContentKind::Car, "old_car", "", ""}, {ModContentKind::Track, "rt_suzuka", "", ""}});
    CHECK(cleared.find("old_car") == std::string::npos);
    CHECK(cleared.find("\"track\"") == std::string::npos);
    CHECK(cleared.find("team_red.zip") != std::string::npos);

    CHECK_THROWS_AS(ac_srv::core::write_mod_download_links("{ not json", links), std::invalid_argument);
}

TEST_CASE("A Track link belongs to the Track it was written for", "[mod-links]")
{
    const auto content = ac_srv::core::write_mod_download_links(
        "", std::vector<ModDownloadLink>{{ModContentKind::Track, "rt_suzuka", "https://example.com/suzuka.zip", ""}});

    auto other = selection();
    other.track = "ks_monza66";
    CHECK(ac_srv::core::read_mod_download_links(content, other)[0] == ModDownloadLink{ModContentKind::Track, "ks_monza66", "", ""});
    CHECK(ac_srv::core::read_mod_download_links(content, selection())[0].url == "https://example.com/suzuka.zip");
}

TEST_CASE("Mod Download Link URLs must be absolute http or https links", "[mod-links]")
{
    using ac_srv::core::is_valid_download_url;
    CHECK(is_valid_download_url("https://example.com/mods/car.zip"));
    CHECK(is_valid_download_url("http://files.example.org:8080/a%20b.7z?dl=1"));
    CHECK(is_valid_download_url("HTTPS://drive.google.com/file/d/abc/view"));
    CHECK_FALSE(is_valid_download_url(""));
    CHECK_FALSE(is_valid_download_url("example.com/car.zip"));
    CHECK_FALSE(is_valid_download_url("ftp://example.com/car.zip"));
    CHECK_FALSE(is_valid_download_url("https://"));
    CHECK_FALSE(is_valid_download_url("https:///car.zip"));
    CHECK_FALSE(is_valid_download_url("https://example.com/my car.zip"));
    CHECK_FALSE(is_valid_download_url("https://example.com/\"car\".zip"));
}

TEST_CASE("Exported content.json offers only the preset's Cars and Track", "[mod-links]")
{
    CHECK(ac_srv::core::cm_content_for(kWrapperContent, selection()) == R"({
  "cars": {
    "rss_formula_hybrid_2021": {
      "version": "1.4",
      "url": "https://example.com/rss_fh_2021.zip",
      "skins": {
        "team_red": {
          "file": "team_red.zip"
        }
      }
    }
  },
  "weather": {
    "sol_01_clear": {
      "file": "sol.zip"
    }
  },
  "track": {
    "url": "https://example.com/suzuka.zip"
  }
}
)");

    // A Track link written for another Track is not offered; nothing left means no file.
    const auto suzuka_only = ac_srv::core::write_mod_download_links(
        "", std::vector<ModDownloadLink>{{ModContentKind::Track, "rt_suzuka", "https://example.com/suzuka.zip", ""}});
    auto other = selection();
    other.track = "ks_monza66";
    CHECK(ac_srv::core::cm_content_for(suzuka_only, other).empty());
    CHECK(ac_srv::core::cm_content_for(suzuka_only, selection()) == R"({
  "track": {
    "url": "https://example.com/suzuka.zip"
  }
}
)");
}

TEST_CASE("Mod Download Links are part of the Server Preset", "[mod-links][preset]")
{
    const auto files = ac_srv::core::preset_files();
    const auto it = std::ranges::find(files, std::string_view{"cm_content/content.json"}, &ac_srv::core::PresetFile::file_name);
    REQUIRE(it != files.end());
    CHECK(it->text == &ac_srv::core::PresetConfig::cm_content);
    CHECK(ac_srv::core::default_preset_config("Race").cm_content.empty());
}
