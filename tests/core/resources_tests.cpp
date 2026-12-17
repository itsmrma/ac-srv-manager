// Verifies the English UI string resources shipped with the WinUI shell cover every key
// the shell, pages, dialogs, preflight rules and runtime controls ask for. Reads the real
// .resw file from the repository once and checks every key against it.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/csp_extensions.hpp>
#include <ac_srv/core/config/realism_rules.hpp>
#include <ac_srv/core/config/server_settings.hpp>
#include <ac_srv/core/preflight.hpp>
#include <ac_srv/core/shell_sections.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace
{
    using ResourceMap = std::unordered_map<std::string, std::string>;

    std::string read_repo_file(const std::filesystem::path& relative)
    {
        std::ifstream in{std::filesystem::path{AC_SRV_REPO_ROOT} / relative, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    // Parses every <data name="..."><value>...</value></data> entry from Resources.resw once.
    const ResourceMap& english_resources()
    {
        static const ResourceMap map = [] {
            const auto resw = read_repo_file("src/app/Strings/en-US/Resources.resw");
            const std::regex entry{"<data name=\"([^\"]+)\"[^>]*>\\s*<value>([^<]*)</value>"};
            ResourceMap parsed;
            for (std::sregex_iterator it{resw.begin(), resw.end(), entry}, end; it != end; ++it)
            {
                parsed.emplace((*it)[1].str(), (*it)[2].str());
            }
            return parsed;
        }();
        return map;
    }

    std::string_view string_value(const ResourceMap& resw, std::string_view key)
    {
        if (const auto it = resw.find(std::string{key}); it != resw.end())
        {
            return it->second;
        }
        return {};
    }

    bool defines_string(const ResourceMap& resw, std::string_view key)
    {
        return !string_value(resw, key).empty();
    }
}

TEST_CASE("English resources define a title for every shell section", "[shell][resources]")
{
    const auto& resw = english_resources();
    for (const auto& section : ac_srv::core::shell_sections())
    {
        INFO("missing key: " << section.title_resource_key);
        CHECK(defines_string(resw, section.title_resource_key));
    }
}

TEST_CASE("English resources define the shell chrome strings", "[shell][resources]")
{
    const auto& resw = english_resources();
    for (const auto* key : {"AppDisplayName", "Nav_Settings", "Settings_Title"})
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define the Server Preset UI strings", "[preset][resources]")
{
    const auto& resw = english_resources();
    for (const auto* key : {"Preset_DefaultName", "Preset_Unsaved", "Preset_Save", "Preset_Revert", "Preset_RevertTooltip",
                            "Preset_SwitcherTooltip", "Preset_NamePlaceholder", "Dialog_Ok", "Dialog_Cancel",
                            "Dialog_ErrorTitle", "Dashboard_Subtitle", "Dashboard_Active", "Dashboard_New",
                            "Dashboard_Duplicate", "Dashboard_Rename", "Dashboard_Delete", "Dashboard_NewTitle",
                            "Dashboard_NewDefaultName", "Dashboard_DuplicateTitle", "Dashboard_CopyName",
                            "Dashboard_RenameTitle", "Dashboard_DeleteTitle", "Dashboard_DeleteMessage", "RawIni_Subtitle",
                            "RawIni_DiffHeader", "RawIni_NoChanges"})
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define the Mod Library and Game Root setup strings", "[library][resources]")
{
    const auto& resw = english_resources();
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
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources label and describe every General & Network setting", "[server-settings][resources]")
{
    const auto& resw = english_resources();
    for (const auto& setting : ac_srv::core::server_settings())
    {
        const auto key = "Server_" + std::string{setting.key};
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
        CHECK(defines_string(resw, key + "_Description"));
    }
}

TEST_CASE("English resources define the Server page strings", "[server-settings][resources]")
{
    const auto& resw = english_resources();
    for (const auto* key :
         {"Server_Subtitle", "Server_Group_IdentityAccess", "Server_Group_Network", "Server_Group_Plugins",
          "Server_InvalidEndpoint", "Welcome_Header", "Welcome_Description", "Welcome_Placeholder", "Blacklist_Header",
          "Blacklist_Description", "Blacklist_GuidPlaceholder", "Blacklist_Add", "Blacklist_SearchPlaceholder",
          "Blacklist_Remove", "Blacklist_Invalid", "Blacklist_Duplicate", "Blacklist_InvalidEntry", "Blacklist_Empty",
          "Blacklist_Count", "JoinLink_Header", "JoinLink_Description", "JoinLink_Address", "JoinLink_AddressPlaceholder",
          "JoinLink_LookUpPublicIp", "JoinLink_PublicIpNote", "JoinLink_PublicIpFailed", "JoinLink_IncludePassword",
          "JoinLink_Link", "JoinLink_Copy", "JoinLink_Copied", "JoinLink_GameAddress", "JoinLink_HttpAddress",
          "JoinLink_NeedsAddress"})
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define the Track & Cars page strings", "[track-cars][resources]")
{
    const auto& resw = english_resources();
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
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define the Entry List page strings", "[entry-list][resources]")
{
    const auto& resw = english_resources();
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
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define the Entry List Auto-Generator strings", "[entry-list][resources]")
{
    const auto& resw = english_resources();
    for (const auto* key :
         {"EntryList_GeneratorTitle", "EntryList_GeneratorSlots", "EntryList_GeneratorCapacity",
          "EntryList_GeneratorNoLayout", "EntryList_GeneratorCars", "EntryList_GeneratorNoCars",
          "EntryList_GeneratorDrivers", "EntryList_GeneratorDriversPlaceholder", "EntryList_GeneratorLoadCsv",
          "EntryList_GeneratorDriverStatus", "EntryList_GeneratorRejected", "EntryList_GeneratorReplace",
          "EntryList_GeneratorRun", "EntryList_GeneratorPickerTitle", "EntryList_GeneratorFileError",
          "EntryList_Generated", "EntryList_GeneratedCapped", "EntryList_GeneratedUnplaced"})
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define every Realism & Rules label, description and choice", "[rules][resources]")
{
    const auto& resw = english_resources();
    for (const auto& rule : ac_srv::core::realism_rules())
    {
        for (const auto key : {rule.label_resource_key, rule.description_resource_key})
        {
            INFO("missing key: " << key);
            CHECK(defines_string(resw, key));
        }
        for (const auto& choice : rule.choices)
        {
            INFO("missing key: " << choice.label_resource_key);
            CHECK(defines_string(resw, choice.label_resource_key));
        }
    }
}

TEST_CASE("English resources define every string key the configuration pages use", "[sessions][weather][rules][resources]")
{
    const auto& resw = english_resources();
    const std::regex key_literal{"L\"((?:Sessions|Weather|Rules|Nav)_[A-Za-z_]+)\""};

    std::set<std::string> keys;
    for (const auto* page : {"src/app/SessionSchedulePage.xaml.cpp", "src/app/WeatherGripPage.xaml.cpp",
                             "src/app/RealismRulesPage.xaml.cpp"})
    {
        const auto source = read_repo_file(page);
        for (std::sregex_iterator it{source.begin(), source.end(), key_literal}, end; it != end; ++it)
        {
            keys.insert((*it)[1].str());
        }
    }

    CHECK(keys.size() > 50);
    for (const auto& key : keys)
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define every structured CSP rule label, description and choice", "[csp][resources]")
{
    const auto& resw = english_resources();
    for (const auto& rule : ac_srv::core::csp_rules())
    {
        for (const auto key : {rule.label_resource_key, rule.description_resource_key})
        {
            INFO("missing key: " << key);
            CHECK(defines_string(resw, key));
        }
        for (const auto& choice : rule.choices)
        {
            INFO("missing key: " << choice.label_resource_key);
            CHECK(defines_string(resw, choice.label_resource_key));
        }
    }
}

TEST_CASE("English resources define every string key the CSP Extensions page uses", "[csp][resources]")
{
    const auto& resw = english_resources();
    const auto source = read_repo_file("src/app/CspPage.xaml.cpp");
    const std::regex key_literal{"L\"((?:Csp|Nav)_[A-Za-z_]+)\""};

    std::set<std::string> keys;
    for (std::sregex_iterator it{source.begin(), source.end(), key_literal}, end; it != end; ++it)
    {
        keys.insert((*it)[1].str());
    }

    CHECK(keys.size() > 30);
    for (const auto& key : keys)
    {
        INFO("missing key: " << key);
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define a message for every Preflight Check rule", "[preflight][resources]")
{
    const auto& resw = english_resources();
    std::set<std::string_view> keys;
    for (const auto rule : ac_srv::core::preflight_rules())
    {
        const auto key = ac_srv::core::preflight_message_key(rule);
        INFO("rule " << static_cast<int>(rule) << " key " << key);
        CHECK(!key.empty());
        CHECK(keys.insert(key).second); // one message per rule
        CHECK(defines_string(resw, key));
    }
    CHECK(keys.size() == 33);
}

TEST_CASE("Preflight messages use exactly the placeholders their rule fills", "[preflight][resources]")
{
    using ac_srv::core::PreflightRule;
    const auto& resw = english_resources();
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
            CHECK((text.find("{" + std::to_string(i) + "}") != std::string_view::npos) == (i < count));
        }
    }
}

TEST_CASE("English resources define every string key the Preflight drawer and Dashboard use", "[preflight][resources]")
{
    const auto& resw = english_resources();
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
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("English resources define every Server Runtime, Console Stream and System Tray string", "[runtime][resources]")
{
    const auto& resw = english_resources();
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
        CHECK(defines_string(resw, key));
    }
}

TEST_CASE("Runtime strings with arguments carry their placeholders", "[runtime][resources]")
{
    const auto& resw = english_resources();
    for (const auto* key : {"Runtime_ManyRunning", "Runtime_StartFailed", "Console_RunningPreset", "Console_StageFolder",
                            "Console_SaveFailed", "Close_Message"})
    {
        INFO(key);
        CHECK(string_value(resw, key).find("{0}") != std::string_view::npos);
    }
    const auto footer = string_value(resw, "Console_Footer");
    CHECK(footer.find("{0}") != std::string_view::npos);
    CHECK(footer.find("{1}") != std::string_view::npos);
}
