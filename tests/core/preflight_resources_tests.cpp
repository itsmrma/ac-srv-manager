// The Preflight Check drawer, the Dashboard import/export commands and every Preflight Check
// message load their English strings from the shipped .resw file; a missing key would show up
// blank in the app.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/preflight.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>

namespace
{
    std::string read_repo_file(const std::filesystem::path& relative)
    {
        std::ifstream in{std::filesystem::path{AC_SRV_REPO_ROOT} / relative, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    // The resource value, or "" when the key is not defined.
    std::string string_value(const std::string& resw, std::string_view key)
    {
        const std::regex entry{"<data name=\"" + std::string{key} + "\"[^>]*>\\s*<value>([^<]+)</value>"};
        std::smatch match;
        return std::regex_search(resw, match, entry) ? match[1].str() : std::string{};
    }
}

TEST_CASE("English resources define a message for every Preflight Check rule", "[preflight][resources]")
{
    const auto resw = read_repo_file("src/app/Strings/en-US/Resources.resw");
    std::set<std::string_view> keys;
    for (const auto rule : ac_srv::core::preflight_rules())
    {
        const auto key = ac_srv::core::preflight_message_key(rule);
        INFO("rule " << static_cast<int>(rule) << " key " << key);
        CHECK(!key.empty());
        CHECK(keys.insert(key).second); // one message per rule
        CHECK(!string_value(resw, key).empty());
    }
    CHECK(keys.size() == 33);
}

TEST_CASE("Preflight messages use exactly the placeholders their rule fills", "[preflight][resources]")
{
    using ac_srv::core::PreflightRule;
    const auto resw = read_repo_file("src/app/Strings/en-US/Resources.resw");
    // Argument counts documented in preflight.hpp.
    const std::pair<PreflightRule, int> expected[]{
        {PreflightRule::InvalidSetting, 2},     {PreflightRule::PortClash, 3},       {PreflightRule::PresetPortConflict, 3},
        {PreflightRule::OsPortInUse, 3},        {PreflightRule::TrackMissing, 1},    {PreflightRule::LayoutMissing, 2},
        {PreflightRule::CarMissing, 1},         {PreflightRule::EntryCarNotInCars, 2}, {PreflightRule::SkinMissing, 3},
        {PreflightRule::PitboxOverflow, 3},     {PreflightRule::MissingCarData, 2},  {PreflightRule::MissingServerBinary, 1},
        {PreflightRule::InvalidCspOption, 3},   {PreflightRule::InvalidDownloadLink, 2}, {PreflightRule::NoSessions, 0},
    };
    for (const auto& [rule, count] : expected)
    {
        const auto text = string_value(resw, ac_srv::core::preflight_message_key(rule));
        INFO(text);
        for (int i = 0; i < 4; ++i)
        {
            CHECK((text.find("{" + std::to_string(i) + "}") != std::string::npos) == (i < count));
        }
    }
}

TEST_CASE("English resources define every string key the Preflight drawer and Dashboard use", "[preflight][resources]")
{
    const auto resw = read_repo_file("src/app/Strings/en-US/Resources.resw");
    const std::regex key_literal{"L\"((?:Preflight|Dashboard|Import|Export|Dialog|Preset)_[A-Za-z_]+)\""};

    std::set<std::string> keys;
    for (const auto* file : {"src/app/MainWindow.Preflight.cpp", "src/app/PreflightUi.cpp", "src/app/DashboardPage.xaml.cpp"})
    {
        const auto source = read_repo_file(file);
        for (std::sregex_iterator it{source.begin(), source.end(), key_literal}, end; it != end; ++it)
        {
            keys.insert((*it)[1].str());
        }
    }

    CHECK(keys.size() > 40);
    for (const auto& key : keys)
    {
        INFO("missing key: " << key);
        CHECK(!string_value(resw, key).empty());
    }
}
