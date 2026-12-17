// Preflight Check rules through run_preflight(): a healthy preset against a fixture Game Root and
// Mod Library, changed one mistake at a time. OS port checks use real sockets.
#include <catch_amalgamated.hpp>

#include "library_fixtures.hpp"

#include <ac_srv/core/preflight.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <string>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

using namespace library_fixtures;
using ac_srv::core::PeerPreset;
using ac_srv::core::PortProtocol;
using ac_srv::core::PreflightContext;
using ac_srv::core::PreflightIssue;
using ac_srv::core::PreflightReport;
using ac_srv::core::PreflightRule;
using ac_srv::core::PreflightSeverity;
using ac_srv::core::PreflightTarget;
using ac_srv::core::PresetConfig;
using ac_srv::core::ShellSection;
namespace library = ac_srv::core::library;

namespace
{
    constexpr auto Error = PreflightSeverity::Error;
    constexpr auto Warning = PreflightSeverity::Warning;

    const std::string kHealthyCfg = "[SERVER]\n"
                                    "NAME=Club\n"
                                    "CARS=abarth500;bmw_m3\n"
                                    "TRACK=magione\n"
                                    "CONFIG_TRACK=\n"
                                    "MAX_CLIENTS=3\n"
                                    "UDP_PORT=9600\n"
                                    "TCP_PORT=9600\n"
                                    "HTTP_PORT=8081\n"
                                    "UDP_PLUGIN_LOCAL_PORT=0\n"
                                    "UDP_PLUGIN_ADDRESS=\n"
                                    "PICKUP_MODE_ENABLED=1\n"
                                    "\n[PRACTICE]\nNAME=Practice\nTIME=10\nIS_OPEN=1\n"
                                    "\n[RACE]\nNAME=Race\nLAPS=5\nTIME=0\nWAIT_TIME=60\nIS_OPEN=1\n"
                                    "\n[WEATHER_0]\nGRAPHICS=3_clear\n";

    const std::string kHealthyEntries = "[CAR_0]\nMODEL=abarth500\nSKIN=red\n"
                                        "[CAR_1]\nMODEL=abarth500\nSKIN=\n"
                                        "[CAR_2]\nMODEL=bmw_m3\nSKIN=white\nGUID=76561198000000001\n";

    std::string replace(std::string text, std::string_view from, std::string_view to)
    {
        const auto at = text.find(from);
        REQUIRE(at != std::string::npos);
        return text.replace(at, from.size(), to);
    }

    library::Car car(std::string id, std::vector<std::string> skins)
    {
        library::Car result;
        result.id = std::move(id);
        result.has_data_acd = true;
        for (auto& skin : skins)
        {
            library::Skin entry;
            entry.id = std::move(skin);
            result.skins.push_back(std::move(entry));
        }
        return result;
    }

    library::Track track(std::string id, std::vector<std::pair<std::string, int>> layouts)
    {
        library::Track result;
        result.id = std::move(id);
        for (auto& [layout_id, pitboxes] : layouts)
        {
            library::TrackLayout layout;
            layout.id = layout_id;
            layout.name = layout_id.empty() ? "Magione" : layout_id;
            layout.pitboxes = pitboxes;
            result.layouts.push_back(std::move(layout));
        }
        return result;
    }

    // A preset, Mod Library and Game Root that pass every rule.
    struct Fixture
    {
        TempDir game_root;
        PresetConfig config;
        std::vector<library::Car> cars{car("abarth500", {"red", "blue"}), car("bmw_m3", {"white"})};
        std::vector<library::Track> tracks{track("magione", {{"", 3}}), track("ks_drag", {{"drag200", 2}})};
        std::vector<PeerPreset> peers;
        PreflightContext context;

        Fixture()
        {
            config.server_cfg = kHealthyCfg;
            config.entry_list = kHealthyEntries;
            const auto& root = game_root.path();
            make_game_root(root);
            write_file(root / "server" / "acServer", "ELF");
            write_file(root / "system" / "data" / "surfaces.ini", "x");
            for (const auto id : {"abarth500", "bmw_m3"})
            {
                write_file(root / "content" / "cars" / id / "data.acd", "acd");
            }
            write_file(root / "content" / "tracks" / "magione" / "models.ini", "x");
            write_file(root / "content" / "tracks" / "magione" / "data" / "surfaces.ini", "x");
            write_file(root / "content" / "tracks" / "ks_drag" / "models_drag200.ini", "x");
            write_file(root / "content" / "tracks" / "ks_drag" / "drag200" / "data" / "surfaces.ini", "x");
            context.port_in_use = [](PortProtocol, std::uint16_t) { return false; };
        }

        PreflightReport run(PreflightTarget target = PreflightTarget::Launch)
        {
            context.target = target;
            context.game_root = game_root.path();
            context.cars = cars;
            context.tracks = tracks;
            context.peers = peers;
            return ac_srv::core::run_preflight(config, context);
        }
    };

    std::vector<PreflightIssue> issues_of(const PreflightReport& report, PreflightRule rule)
    {
        std::vector<PreflightIssue> found;
        std::ranges::copy_if(report.issues, std::back_inserter(found), [&](const PreflightIssue& issue) { return issue.rule == rule; });
        return found;
    }

    // A socket bound on all interfaces at an OS-chosen port, closed on destruction.
    class BoundSocket
    {
    public:
        explicit BoundSocket(PortProtocol protocol)
        {
            WSADATA data{};
            REQUIRE(::WSAStartup(MAKEWORD(2, 2), &data) == 0);
            m_socket = ::socket(AF_INET, protocol == PortProtocol::Udp ? SOCK_DGRAM : SOCK_STREAM,
                                protocol == PortProtocol::Udp ? IPPROTO_UDP : IPPROTO_TCP);
            REQUIRE(m_socket != INVALID_SOCKET);
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_ANY);
            REQUIRE(::bind(m_socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
            if (protocol == PortProtocol::Tcp)
            {
                REQUIRE(::listen(m_socket, 1) == 0);
            }
            int length = sizeof(address);
            REQUIRE(::getsockname(m_socket, reinterpret_cast<sockaddr*>(&address), &length) == 0);
            m_port = ntohs(address.sin_port);
        }
        ~BoundSocket()
        {
            ::closesocket(m_socket);
            ::WSACleanup();
        }
        BoundSocket(const BoundSocket&) = delete;
        BoundSocket& operator=(const BoundSocket&) = delete;

        [[nodiscard]] std::uint16_t port() const noexcept { return m_port; }

    private:
        SOCKET m_socket = INVALID_SOCKET;
        std::uint16_t m_port = 0;
    };
}

TEST_CASE("A healthy Server Preset passes the Preflight Check", "[preflight]")
{
    Fixture f;
    for (const auto target : {PreflightTarget::Launch, PreflightTarget::ExportWindows, PreflightTarget::ExportLinux})
    {
        const auto report = f.run(target);
        CHECK(report.issues.empty());
        CHECK_FALSE(report.blocking());
    }
}

TEST_CASE("Preflight flags invalid General & Network values", "[preflight]")
{
    Fixture f;
    f.config.server_cfg = replace(kHealthyCfg, "HTTP_PORT=8081", "HTTP_PORT=80810");
    f.config.server_cfg = replace(f.config.server_cfg, "UDP_PLUGIN_ADDRESS=", "UDP_PLUGIN_ADDRESS=localhost");

    const auto report = f.run();

    CHECK(issues_of(report, PreflightRule::InvalidSetting) ==
          std::vector<PreflightIssue>{{PreflightRule::InvalidSetting, Error, ShellSection::Server, {"HTTP_PORT", "80810"}},
                                      {PreflightRule::InvalidSetting, Error, ShellSection::Server, {"UDP_PLUGIN_ADDRESS", "localhost"}}});
    CHECK(report.blocking());
}

TEST_CASE("Preflight flags two listeners of one preset on the same port and protocol", "[preflight][ports]")
{
    Fixture f;
    // UDP 9600 and TCP 9600 coexist; HTTP is TCP too, and the plugin port is UDP.
    f.config.server_cfg = replace(kHealthyCfg, "HTTP_PORT=8081", "HTTP_PORT=9600");
    f.config.server_cfg = replace(f.config.server_cfg, "UDP_PLUGIN_LOCAL_PORT=0", "UDP_PLUGIN_LOCAL_PORT=9600");

    const auto report = f.run();

    CHECK(issues_of(report, PreflightRule::PortClash) ==
          std::vector<PreflightIssue>{
              {PreflightRule::PortClash, Error, ShellSection::Server, {"HTTP_PORT", "TCP_PORT", "9600"}},
              {PreflightRule::PortClash, Error, ShellSection::Server, {"UDP_PLUGIN_LOCAL_PORT", "UDP_PORT", "9600"}},
          });
}

TEST_CASE("Preflight flags ports shared with running and saved Server Presets", "[preflight][ports]")
{
    Fixture f;
    f.peers.push_back({"live", "Live Race", "[SERVER]\nUDP_PORT=9600\nTCP_PORT=9700\nHTTP_PORT=8081\n", true});
    f.peers.push_back({"saved", "Saved Event", "[SERVER]\nUDP_PORT=9601\nTCP_PORT=9600\nHTTP_PORT=8091\n", false});

    const auto report = f.run();

    // Same number and protocol only: UDP 9600 and TCP 9600 are different listeners.
    CHECK(issues_of(report, PreflightRule::PresetPortConflict) ==
          std::vector<PreflightIssue>{
              {PreflightRule::PresetPortConflict, Error, ShellSection::Server, {"UDP_PORT", "9600", "Live Race"}},
              {PreflightRule::PresetPortConflict, Error, ShellSection::Server, {"HTTP_PORT", "8081", "Live Race"}},
              {PreflightRule::PresetPortConflict, Warning, ShellSection::Server, {"TCP_PORT", "9600", "Saved Event"}},
          });

    // Exports run elsewhere: local port checks do not apply.
    CHECK(issues_of(f.run(PreflightTarget::ExportLinux), PreflightRule::PresetPortConflict).empty());
}

TEST_CASE("Preflight flags ports another program holds, probing the OS with real sockets", "[preflight][ports]")
{
    BoundSocket udp{PortProtocol::Udp};
    BoundSocket tcp{PortProtocol::Tcp};
    CHECK(ac_srv::core::is_os_port_in_use(PortProtocol::Udp, udp.port()));
    CHECK(ac_srv::core::is_os_port_in_use(PortProtocol::Tcp, tcp.port()));

    Fixture f;
    f.context.port_in_use = ac_srv::core::is_os_port_in_use;
    f.config.server_cfg = replace(kHealthyCfg, "UDP_PORT=9600", "UDP_PORT=" + std::to_string(udp.port()));
    f.config.server_cfg = replace(f.config.server_cfg, "TCP_PORT=9600", "TCP_PORT=" + std::to_string(tcp.port()));
    f.config.server_cfg = replace(f.config.server_cfg, "HTTP_PORT=8081", "HTTP_PORT=" + std::to_string(udp.port()));

    const auto report = f.run();

    // HTTP_PORT is TCP: the UDP socket on the same number does not block it (unless another
    // program happens to hold that TCP port too, which this check tolerates).
    const auto os = issues_of(report, PreflightRule::OsPortInUse);
    REQUIRE(os.size() >= 2);
    CHECK(os[0] == PreflightIssue{PreflightRule::OsPortInUse, Error, ShellSection::Server, {"UDP_PORT", std::to_string(udp.port()), "UDP"}});
    CHECK(os[1] == PreflightIssue{PreflightRule::OsPortInUse, Error, ShellSection::Server, {"TCP_PORT", std::to_string(tcp.port()), "TCP"}});
    CHECK(issues_of(f.run(PreflightTarget::ExportWindows), PreflightRule::OsPortInUse).empty());
}

TEST_CASE("Ports a running preset holds are reported as a preset conflict, not as an OS conflict", "[preflight][ports]")
{
    Fixture f;
    f.context.port_in_use = [](PortProtocol, std::uint16_t port) { return port == 9600; };
    f.peers.push_back({"live", "Live Race", "[SERVER]\nUDP_PORT=9600\nTCP_PORT=9600\nHTTP_PORT=8090\n", true});

    const auto report = f.run();

    CHECK(issues_of(report, PreflightRule::PresetPortConflict).size() == 2);
    CHECK(issues_of(report, PreflightRule::OsPortInUse).empty());
}

TEST_CASE("Preflight flags a Track, Track Layout or Car the Mod Library does not provide", "[preflight][content]")
{
    Fixture f;
    f.config.server_cfg = replace(kHealthyCfg, "CARS=abarth500;bmw_m3", "CARS=abarth500;bmw_m3;ghost_car");
    auto report = f.run();
    CHECK(issues_of(report, PreflightRule::CarMissing) ==
          std::vector<PreflightIssue>{{PreflightRule::CarMissing, Error, ShellSection::TrackAndCars, {"ghost_car"}}});
    // Not installed: reported once, not again as missing checksum data.
    CHECK(issues_of(report, PreflightRule::MissingCarData).empty());

    f.config.server_cfg = replace(kHealthyCfg, "TRACK=magione", "TRACK=nowhere");
    report = f.run();
    CHECK(issues_of(report, PreflightRule::TrackMissing) ==
          std::vector<PreflightIssue>{{PreflightRule::TrackMissing, Error, ShellSection::TrackAndCars, {"nowhere"}}});
    CHECK(issues_of(report, PreflightRule::MissingTrackSurfaces).empty());

    f.config.server_cfg = replace(kHealthyCfg, "TRACK=magione\nCONFIG_TRACK=", "TRACK=ks_drag\nCONFIG_TRACK=drag999");
    CHECK(issues_of(f.run(), PreflightRule::LayoutMissing) ==
          std::vector<PreflightIssue>{{PreflightRule::LayoutMissing, Error, ShellSection::TrackAndCars, {"ks_drag", "drag999"}}});

    f.config.server_cfg = replace(kHealthyCfg, "TRACK=magione", "TRACK=");
    CHECK(issues_of(f.run(), PreflightRule::TrackNotSelected).size() == 1);

    f.config.server_cfg = replace(kHealthyCfg, "CARS=abarth500;bmw_m3", "CARS=");
    CHECK(issues_of(f.run(), PreflightRule::NoCars).size() == 1);
}

TEST_CASE("Preflight checks every Entry Slot against CARS, the car's skins and Steam64 GUIDs", "[preflight][entry-list]")
{
    Fixture f;
    f.config.entry_list = "[CAR_0]\nMODEL=abarth500\nSKIN=green\n"
                          "[CAR_1]\nMODEL=ferrari_458\n"
                          "[CAR_2]\nMODEL=abarth500\nGUID=12345\n";

    const auto report = f.run();

    CHECK(issues_of(report, PreflightRule::SkinMissing) ==
          std::vector<PreflightIssue>{{PreflightRule::SkinMissing, Warning, ShellSection::EntryList, {"0", "abarth500", "green"}}});
    CHECK(issues_of(report, PreflightRule::EntryCarNotInCars) ==
          std::vector<PreflightIssue>{{PreflightRule::EntryCarNotInCars, Error, ShellSection::EntryList, {"1", "ferrari_458"}}});
    CHECK(issues_of(report, PreflightRule::InvalidEntryGuid) ==
          std::vector<PreflightIssue>{{PreflightRule::InvalidEntryGuid, Warning, ShellSection::EntryList, {"2", "12345"}}});
    CHECK(issues_of(report, PreflightRule::CarWithoutSlot) ==
          std::vector<PreflightIssue>{{PreflightRule::CarWithoutSlot, Warning, ShellSection::EntryList, {"bmw_m3"}}});

    f.config.entry_list.clear();
    CHECK(issues_of(f.run(), PreflightRule::EmptyEntryList) ==
          std::vector<PreflightIssue>{{PreflightRule::EmptyEntryList, Error, ShellSection::EntryList, {}}});
}

TEST_CASE("Preflight flags more Entry Slots or clients than the Track Layout has pitboxes", "[preflight][entry-list]")
{
    Fixture f;
    f.config.entry_list = kHealthyEntries + "[CAR_3]\nMODEL=abarth500\n";
    f.config.server_cfg = replace(kHealthyCfg, "MAX_CLIENTS=3", "MAX_CLIENTS=5");

    const auto report = f.run();

    CHECK(issues_of(report, PreflightRule::PitboxOverflow) ==
          std::vector<PreflightIssue>{{PreflightRule::PitboxOverflow, Error, ShellSection::EntryList, {"4", "3", "Magione"}}});
    CHECK(issues_of(report, PreflightRule::MaxClientsAbovePitboxes) ==
          std::vector<PreflightIssue>{{PreflightRule::MaxClientsAbovePitboxes, Warning, ShellSection::Server, {"5", "3"}}});
}

TEST_CASE("Preflight flags MAX_CLIENTS that does not match the Entry List", "[preflight][entry-list]")
{
    Fixture f;
    f.config.server_cfg = replace(kHealthyCfg, "MAX_CLIENTS=3", "MAX_CLIENTS=2");
    CHECK(issues_of(f.run(), PreflightRule::MaxClientsBelowSlots) ==
          std::vector<PreflightIssue>{{PreflightRule::MaxClientsBelowSlots, Warning, ShellSection::Server, {"2", "3"}}});

    f.tracks[0].layouts[0].pitboxes = 30;
    f.config.server_cfg = replace(kHealthyCfg, "MAX_CLIENTS=3", "MAX_CLIENTS=8");
    const auto report = f.run();
    CHECK(issues_of(report, PreflightRule::MaxClientsAboveSlots) ==
          std::vector<PreflightIssue>{{PreflightRule::MaxClientsAboveSlots, Warning, ShellSection::Server, {"8", "3"}}});
    CHECK(issues_of(report, PreflightRule::MaxClientsAbovePitboxes).empty());
}

TEST_CASE("Preflight flags checksum files and server binaries the Game Root lacks", "[preflight][checksum]")
{
    Fixture f;
    const auto root = f.game_root.path();
    fs::remove(root / "content" / "cars" / "bmw_m3" / "data.acd");
    fs::remove(root / "content" / "tracks" / "magione" / "models.ini");
    fs::remove(root / "content" / "tracks" / "magione" / "data" / "surfaces.ini");
    fs::remove(root / "system" / "data" / "surfaces.ini");
    fs::remove(root / "server" / "acServer");

    const auto launch = f.run();
    const auto magione = root / "content" / "tracks" / "magione";
    CHECK(issues_of(launch, PreflightRule::MissingCarData) ==
          std::vector<PreflightIssue>{{PreflightRule::MissingCarData, Error, ShellSection::TrackAndCars,
                                       {"bmw_m3", (root / "content" / "cars" / "bmw_m3" / "data.acd").string()}}});
    CHECK(issues_of(launch, PreflightRule::MissingTrackSurfaces) ==
          std::vector<PreflightIssue>{{PreflightRule::MissingTrackSurfaces, Error, ShellSection::TrackAndCars,
                                       {"magione", (magione / "data" / "surfaces.ini").string()}}});
    CHECK(issues_of(launch, PreflightRule::MissingTrackModels) ==
          std::vector<PreflightIssue>{{PreflightRule::MissingTrackModels, Warning, ShellSection::TrackAndCars,
                                       {"magione", (magione / "models.ini").string()}}});
    CHECK(issues_of(launch, PreflightRule::MissingSystemSurfaces) ==
          std::vector<PreflightIssue>{{PreflightRule::MissingSystemSurfaces, Error, ShellSection::TrackAndCars,
                                       {(root / "system" / "data" / "surfaces.ini").string()}}});
    // A launch uses acServer.exe, which is still there; a Linux export needs acServer.
    CHECK(issues_of(launch, PreflightRule::MissingServerBinary).empty());
    CHECK(issues_of(f.run(PreflightTarget::ExportWindows), PreflightRule::MissingServerBinary).empty());
    CHECK(issues_of(f.run(PreflightTarget::ExportLinux), PreflightRule::MissingServerBinary) ==
          std::vector<PreflightIssue>{{PreflightRule::MissingServerBinary, Error, ShellSection::Dashboard,
                                       {(root / "server" / "acServer").string()}}});
}

TEST_CASE("Preflight flags a Session Schedule acServer cannot run", "[preflight][sessions]")
{
    Fixture f;
    f.config.server_cfg = replace(kHealthyCfg, "LAPS=5\nTIME=0", "LAPS=0\nTIME=0");
    f.config.server_cfg = replace(f.config.server_cfg, "[PRACTICE]\nNAME=Practice\nTIME=10", "[PRACTICE]\nNAME=Practice\nTIME=0");
    f.config.server_cfg += "\n[BOOK]\nNAME=Booking\nTIME=5\n";

    const auto report = f.run();

    CHECK(issues_of(report, PreflightRule::RaceWithoutLength) ==
          std::vector<PreflightIssue>{{PreflightRule::RaceWithoutLength, Error, ShellSection::Sessions, {}}});
    CHECK(issues_of(report, PreflightRule::SessionWithoutDuration) ==
          std::vector<PreflightIssue>{{PreflightRule::SessionWithoutDuration, Error, ShellSection::Sessions, {"PRACTICE"}}});
    CHECK(issues_of(report, PreflightRule::BookingIgnoredInPickupMode) ==
          std::vector<PreflightIssue>{{PreflightRule::BookingIgnoredInPickupMode, Warning, ShellSection::Sessions, {}}});

    f.config.server_cfg = "[SERVER]\nCARS=abarth500;bmw_m3\nTRACK=magione\nMAX_CLIENTS=3\n";
    const auto bare = f.run();
    CHECK(issues_of(bare, PreflightRule::NoSessions) ==
          std::vector<PreflightIssue>{{PreflightRule::NoSessions, Error, ShellSection::Sessions, {}}});
    CHECK(issues_of(bare, PreflightRule::NoWeather) ==
          std::vector<PreflightIssue>{{PreflightRule::NoWeather, Warning, ShellSection::Conditions, {}}});
}

TEST_CASE("Preflight flags malformed CSP Extension fields", "[preflight][csp]")
{
    Fixture f;
    f.config.server_cfg = replace(kHealthyCfg, "TRACK=magione", "TRACK=csp/abc/../magione");
    f.config.csp_extra_options = "[EXTRA_RULES]\nALLOW_WRONG_WAY=maybe\nCUSTOM_KEY=anything\n";
    f.config.cm_content = R"({"cars":{"abarth500":{"url":"ftp://bad"}},"track":{"id":"magione","url":"https://ok.example/t.zip"}})";

    auto report = f.run();

    CHECK(issues_of(report, PreflightRule::MalformedCspTrack) ==
          std::vector<PreflightIssue>{{PreflightRule::MalformedCspTrack, Error, ShellSection::CspExtensions, {"csp/abc/../magione"}}});
    CHECK(issues_of(report, PreflightRule::InvalidCspOption) ==
          std::vector<PreflightIssue>{{PreflightRule::InvalidCspOption, Warning, ShellSection::CspExtensions,
                                       {"EXTRA_RULES", "ALLOW_WRONG_WAY", "maybe"}}});
    CHECK(issues_of(report, PreflightRule::InvalidDownloadLink) ==
          std::vector<PreflightIssue>{{PreflightRule::InvalidDownloadLink, Warning, ShellSection::CspExtensions, {"abarth500", "ftp://bad"}}});

    f.config.server_cfg = replace(kHealthyCfg, "TRACK=magione", "TRACK=csp/2144/../magione"); // well-formed
    f.config.csp_extra_options.clear();
    f.config.cm_content = "{ not json";
    report = f.run();
    CHECK(issues_of(report, PreflightRule::MalformedCspTrack).empty());
    CHECK(issues_of(report, PreflightRule::TrackMissing).empty());
    CHECK(issues_of(report, PreflightRule::MalformedContentJson) ==
          std::vector<PreflightIssue>{{PreflightRule::MalformedContentJson, Warning, ShellSection::CspExtensions, {}}});
}

TEST_CASE("Preflight flags Blacklist lines that are not Steam64 GUIDs", "[preflight]")
{
    Fixture f;
    f.config.blacklist = "76561198000000001\nnot-a-guid\n";
    CHECK(issues_of(f.run(), PreflightRule::InvalidBlacklistEntry) ==
          std::vector<PreflightIssue>{{PreflightRule::InvalidBlacklistEntry, Warning, ShellSection::Server, {"not-a-guid"}}});
}

TEST_CASE("Preflight lists errors before warnings and counts both", "[preflight]")
{
    Fixture f;
    f.config.blacklist = "oops\n";
    f.config.server_cfg = replace(kHealthyCfg, "CARS=abarth500;bmw_m3", "CARS=abarth500;bmw_m3;ghost_car");

    const auto report = f.run();

    REQUIRE(report.issues.size() == 3);
    CHECK(report.issues[0].rule == PreflightRule::CarMissing);
    CHECK(report.issues[1].severity == Warning);
    CHECK(report.issues[2].severity == Warning);
    CHECK(report.errors() == 1);
    CHECK(report.warnings() == 2);
    CHECK(report.blocking());
}

TEST_CASE("Without a Game Root the checksum checks are skipped", "[preflight][checksum]")
{
    Fixture f;
    f.context.target = PreflightTarget::Launch;
    f.context.cars = f.cars;
    f.context.tracks = f.tracks;
    f.context.game_root.reset();
    fs::remove(f.game_root / "system" / "data" / "surfaces.ini");
    CHECK(ac_srv::core::run_preflight(f.config, f.context).issues.empty());
}
