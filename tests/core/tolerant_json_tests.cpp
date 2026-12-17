#include <catch_amalgamated.hpp>

#include <ac_srv/core/library/tolerant_json.hpp>

#include <nlohmann/json.hpp>

#include <string>

using ac_srv::core::library::sanitize_ac_json;

namespace
{
    // Parses the sanitized text as strict JSON (throws on failure).
    nlohmann::json strict_parse(std::string_view raw)
    {
        return nlohmann::json::parse(sanitize_ac_json(raw).text);
    }
}

TEST_CASE("A UTF-8 byte order mark is removed", "[library][json]")
{
    const auto result = sanitize_ac_json("\xEF\xBB\xBF{\"name\": \"Ferrari 458 Italia\"}");

    CHECK(result.text.starts_with("{"));
    CHECK(nlohmann::json::parse(result.text).at("name") == "Ferrari 458 Italia");
}

TEST_CASE("Literal newlines and tabs inside strings are escaped", "[library][json]")
{
    // Shape of the stock Kunos ui_car.json descriptions.
    const auto result = sanitize_ac_json("{\"description\": \"First line\r\nSecond\tline\", \"name\": \"Abarth 500\"}");

    const auto value = nlohmann::json::parse(result.text);
    CHECK(value.at("description") == "First line\r\nSecond\tline");
    CHECK(value.at("name") == "Abarth 500");
    CHECK_FALSE(result.diagnostics.empty());
}

TEST_CASE("Line and block comments outside strings are removed", "[library][json]")
{
    const auto value = strict_parse("{\n  // car name\n  \"name\": \"BMW M3 E30\", /* class */ \"class\": \"street\"\n}");
    CHECK(value.at("name") == "BMW M3 E30");
    CHECK(value.at("class") == "street");
}

TEST_CASE("Comment markers inside strings are kept", "[library][json]")
{
    const auto value = strict_parse("{\"url\": \"https://example.com/mods\"}");
    CHECK(value.at("url") == "https://example.com/mods");
}

TEST_CASE("Trailing commas in objects and arrays are removed", "[library][json]")
{
    const auto value = strict_parse("{\"tags\": [\"#Race\", \"#GT3\",], \"year\": 2015,\n}");
    CHECK(value.at("tags") == nlohmann::json::array({"#Race", "#GT3"}));
    CHECK(value.at("year") == 2015);
}

TEST_CASE("Stray backslashes in Windows paths are kept literally", "[library][json]")
{
    const auto value = strict_parse(R"({"author": "C:\mods\cars", "note": "say \"hi\""})");
    CHECK(value.at("author") == R"(C:\mods\cars)");
    CHECK(value.at("note") == R"(say "hi")");
}

TEST_CASE("Unescaped quotes inside a string are kept as text", "[library][json]")
{
    const auto value = strict_parse("{\"description\": \"The \"Monster\" of the Nurburgring\", \"name\": \"X\"}");
    CHECK(value.at("description") == "The \"Monster\" of the Nurburgring");
    CHECK(value.at("name") == "X");
}

TEST_CASE("Windows-1252 text is converted to UTF-8", "[library][json]")
{
    // "Nürburgring – GP" encoded in Windows-1252 (0xFC u-umlaut, 0x96 en dash).
    const auto result = sanitize_ac_json("{\"name\": \"N\xFC" "rburgring \x96 GP\"}");

    CHECK(nlohmann::json::parse(result.text).at("name") == "N\xC3\xBC" "rburgring \xE2\x80\x93 GP");
    CHECK_FALSE(result.diagnostics.empty());
}

TEST_CASE("Valid UTF-8 text is left untouched and reports no repairs", "[library][json]")
{
    const std::string clean = "{\"name\": \"Autodromo Nazionale Monza \xE2\x80\x93 GP\", \"length\": \"5793m\"}";
    const auto result = sanitize_ac_json(clean);

    CHECK(result.text == clean);
    CHECK(result.diagnostics.empty());
}

TEST_CASE("UTF-16LE text with a byte order mark is converted to UTF-8", "[library][json]")
{
    const std::string utf16{"\xFF\xFE{\0\"\0n\0\"\0:\0\"\0\xE9\0\"\0}\0", 20};
    CHECK(strict_parse(utf16).at("n") == "\xC3\xA9");
}

TEST_CASE("Hopelessly broken input never throws", "[library][json]")
{
    for (const std::string_view raw : {std::string_view{""}, std::string_view{"{\"name\": \"unterminated"},
                                       std::string_view{"\\\\\\"}, std::string_view{"/*"}, std::string_view{"\xFF\xFE{"}})
    {
        CHECK_NOTHROW(sanitize_ac_json(raw));
    }
}

TEST_CASE("Bare values that are not valid JSON are kept as text", "[library][json]")
{
    // Seen in shipped skins: "number": 02, and unquoted words in community mods.
    const auto result = sanitize_ac_json("{\n  \"number\": 02,\n  \"run\": clockwise,\n  pitboxes: 24,\n  \"ok\": true, \"x\": -1.5e3, \"n\": null\n}");

    const auto value = nlohmann::json::parse(result.text);
    CHECK(value.at("number") == "02");
    CHECK(value.at("run") == "clockwise");
    CHECK(value.at("pitboxes") == 24);
    CHECK(value.at("ok") == true);
    CHECK(value.at("x") == -1500.0);
    CHECK(value.at("n").is_null());
    CHECK_FALSE(result.diagnostics.empty());
}
