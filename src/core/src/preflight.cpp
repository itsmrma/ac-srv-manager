#include <ac_srv/core/preflight.hpp>

#include <ac_srv/core/config/blacklist.hpp>
#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/config/csp_extensions.hpp>
#include <ac_srv/core/config/entry_list.hpp>
#include <ac_srv/core/config/ini_document.hpp>
#include <ac_srv/core/config/mod_download_links.hpp>
#include <ac_srv/core/config/server_settings.hpp>
#include <ac_srv/core/library/content_queries.hpp>
#include <ac_srv/core/stage_export.hpp>

#include "config/ini_text.hpp"

#include <nlohmann/json.hpp>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include <algorithm>
#include <array>
#include <charconv>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")

namespace ac_srv::core
{
    namespace
    {
        using enum PreflightRule;
        using enum PreflightSeverity;
        namespace fs = std::filesystem;

        struct RuleInfo
        {
            PreflightRule rule;
            std::string_view key;
        };

        constexpr std::array kRules{
            RuleInfo{InvalidSetting, "Preflight_InvalidSetting"},
            RuleInfo{PortClash, "Preflight_PortClash"},
            RuleInfo{PresetPortConflict, "Preflight_PresetPortConflict"},
            RuleInfo{OsPortInUse, "Preflight_OsPortInUse"},
            RuleInfo{TrackNotSelected, "Preflight_TrackNotSelected"},
            RuleInfo{TrackMissing, "Preflight_TrackMissing"},
            RuleInfo{LayoutMissing, "Preflight_LayoutMissing"},
            RuleInfo{CarMissing, "Preflight_CarMissing"},
            RuleInfo{NoCars, "Preflight_NoCars"},
            RuleInfo{EmptyEntryList, "Preflight_EmptyEntryList"},
            RuleInfo{EntryCarNotInCars, "Preflight_EntryCarNotInCars"},
            RuleInfo{SkinMissing, "Preflight_SkinMissing"},
            RuleInfo{CarWithoutSlot, "Preflight_CarWithoutSlot"},
            RuleInfo{InvalidEntryGuid, "Preflight_InvalidEntryGuid"},
            RuleInfo{PitboxOverflow, "Preflight_PitboxOverflow"},
            RuleInfo{MaxClientsAbovePitboxes, "Preflight_MaxClientsAbovePitboxes"},
            RuleInfo{MaxClientsBelowSlots, "Preflight_MaxClientsBelowSlots"},
            RuleInfo{MaxClientsAboveSlots, "Preflight_MaxClientsAboveSlots"},
            RuleInfo{MissingCarData, "Preflight_MissingCarData"},
            RuleInfo{MissingTrackSurfaces, "Preflight_MissingTrackSurfaces"},
            RuleInfo{MissingTrackModels, "Preflight_MissingTrackModels"},
            RuleInfo{MissingSystemSurfaces, "Preflight_MissingSystemSurfaces"},
            RuleInfo{MissingServerBinary, "Preflight_MissingServerBinary"},
            RuleInfo{NoSessions, "Preflight_NoSessions"},
            RuleInfo{SessionWithoutDuration, "Preflight_SessionWithoutDuration"},
            RuleInfo{RaceWithoutLength, "Preflight_RaceWithoutLength"},
            RuleInfo{BookingIgnoredInPickupMode, "Preflight_BookingIgnoredInPickupMode"},
            RuleInfo{NoWeather, "Preflight_NoWeather"},
            RuleInfo{MalformedCspTrack, "Preflight_MalformedCspTrack"},
            RuleInfo{InvalidCspOption, "Preflight_InvalidCspOption"},
            RuleInfo{InvalidDownloadLink, "Preflight_InvalidDownloadLink"},
            RuleInfo{MalformedContentJson, "Preflight_MalformedContentJson"},
            RuleInfo{InvalidBlacklistEntry, "Preflight_InvalidBlacklistEntry"},
        };

        constexpr std::array kAllRules = [] {
            std::array<PreflightRule, kRules.size()> rules{};
            for (std::size_t i = 0; i < kRules.size(); ++i)
            {
                rules[i] = kRules[i].rule;
            }
            return rules;
        }();

        // A listener acServer opens for a preset.
        struct Listener
        {
            std::string_view key;
            PortProtocol protocol;
            int port = 0;
        };

        constexpr std::array<std::pair<std::string_view, PortProtocol>, 4> kPortKeys{{
            {"UDP_PORT", PortProtocol::Udp},
            {"TCP_PORT", PortProtocol::Tcp},
            {"HTTP_PORT", PortProtocol::Tcp},
            {"UDP_PLUGIN_LOCAL_PORT", PortProtocol::Udp}, // 0 = no plugin
        }};

        std::optional<int> to_int(std::string_view text)
        {
            int value = 0;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (text.empty() || error != std::errc{} || end != text.data() + text.size())
            {
                return std::nullopt;
            }
            return value;
        }

        // The ports a preset listens on; keys with an invalid value are left out.
        std::vector<Listener> listeners_of(std::string_view server_cfg)
        {
            std::vector<Listener> listeners;
            for (const auto& [key, protocol] : kPortKeys)
            {
                const auto port = to_int(server_setting_value(server_cfg, key));
                if (port && *port > 0 && *port <= 65535)
                {
                    listeners.push_back({key, protocol, *port});
                }
            }
            return listeners;
        }

        std::string_view without_comment(std::string_view value)
        {
            value = value.substr(0, value.find(';'));
            const auto last = value.find_last_not_of(" \t");
            return last == std::string_view::npos ? std::string_view{} : value.substr(0, last + 1);
        }

        std::string path_text(const fs::path& path)
        {
            const auto text = path.u8string();
            return std::string{text.begin(), text.end()};
        }

        class Checker
        {
        public:
            Checker(const PresetConfig& config, const PreflightContext& context)
                : m_config{config},
                  m_context{context},
                  m_server{IniDocument::parse(config.server_cfg)},
                  m_selection{read_content_selection(config.server_cfg)},
                  m_slots{read_entry_list(config.entry_list)}
            {
            }

            PreflightReport run()
            {
                check_settings();
                if (m_context.target == PreflightTarget::Launch)
                {
                    check_ports();
                }
                check_content();
                check_entry_list();
                check_checksum_files();
                check_sessions();
                check_csp();
                check_blacklist();

                PreflightReport report;
                report.issues = std::move(m_issues);
                std::ranges::stable_partition(report.issues, [](const PreflightIssue& issue) { return issue.severity == Error; });
                return report;
            }

        private:
            void add(PreflightRule rule, PreflightSeverity severity, ShellSection section, std::vector<std::string> args = {})
            {
                m_issues.push_back({rule, severity, section, std::move(args)});
            }

            const library::Car* find_car(std::string_view id) const
            {
                const auto it = std::ranges::find(m_context.cars, id, &library::Car::id);
                return it == m_context.cars.end() ? nullptr : &*it;
            }

            const library::Track* find_track(std::string_view id) const
            {
                const auto it = std::ranges::find(m_context.tracks, id, &library::Track::id);
                return it == m_context.tracks.end() ? nullptr : &*it;
            }

            std::optional<int> max_clients() const
            {
                return to_int(server_setting_value(m_config.server_cfg, "MAX_CLIENTS"));
            }

            void check_settings()
            {
                const auto doc = IniDocument::parse(m_config.server_cfg);
                for (const auto& setting : server_settings())
                {
                    const auto value = doc.get("SERVER", setting.key);
                    if (value && !is_valid_server_setting(setting, *value))
                    {
                        add(InvalidSetting, Error, ShellSection::Server, {std::string{setting.key}, *value});
                    }
                }
            }

            void check_ports()
            {
                const auto mine = listeners_of(m_config.server_cfg);
                for (std::size_t i = 0; i < mine.size(); ++i)
                {
                    for (std::size_t j = 0; j < i; ++j)
                    {
                        if (mine[i].protocol == mine[j].protocol && mine[i].port == mine[j].port)
                        {
                            add(PortClash, Error, ShellSection::Server,
                                {std::string{mine[i].key}, std::string{mine[j].key}, std::to_string(mine[i].port)});
                        }
                    }
                }

                for (const auto& listener : mine)
                {
                    bool held_by_running_peer = false;
                    for (const auto& peer : m_context.peers)
                    {
                        const auto theirs = listeners_of(peer.server_cfg);
                        const bool shared = std::ranges::any_of(theirs, [&](const Listener& other) {
                            return other.protocol == listener.protocol && other.port == listener.port;
                        });
                        if (shared)
                        {
                            held_by_running_peer = held_by_running_peer || peer.running;
                            add(PresetPortConflict, peer.running ? Error : Warning, ShellSection::Server,
                                {std::string{listener.key}, std::to_string(listener.port), peer.name});
                        }
                    }
                    if (!held_by_running_peer && m_context.port_in_use &&
                        m_context.port_in_use(listener.protocol, static_cast<std::uint16_t>(listener.port)))
                    {
                        add(OsPortInUse, Error, ShellSection::Server,
                            {std::string{listener.key}, std::to_string(listener.port),
                             listener.protocol == PortProtocol::Udp ? "UDP" : "TCP"});
                    }
                }
            }

            void check_content()
            {
                const auto raw_track = m_server.get("SERVER", "TRACK").value_or("");
                if (raw_track.starts_with("csp/") && !CspTrack::parse(raw_track).requirement.required())
                {
                    add(MalformedCspTrack, Error, ShellSection::CspExtensions, {raw_track});
                }

                if (m_selection.track.empty())
                {
                    add(TrackNotSelected, Error, ShellSection::TrackAndCars);
                }
                else if (const auto* track = find_track(m_selection.track); !track)
                {
                    add(TrackMissing, Error, ShellSection::TrackAndCars, {m_selection.track});
                }
                else if (m_layout = library::find_layout(*track, m_selection.config_track); !m_layout)
                {
                    add(LayoutMissing, Error, ShellSection::TrackAndCars, {m_selection.track, m_selection.config_track});
                }

                if (m_selection.cars.empty())
                {
                    add(NoCars, Error, ShellSection::TrackAndCars);
                }
                for (const auto& car : m_selection.cars)
                {
                    if (!find_car(car))
                    {
                        add(CarMissing, Error, ShellSection::TrackAndCars, {car});
                    }
                }
            }

            void check_entry_list()
            {
                if (m_slots.empty())
                {
                    add(EmptyEntryList, Error, ShellSection::EntryList);
                }
                for (std::size_t i = 0; i < m_slots.size(); ++i)
                {
                    const auto& slot = m_slots[i];
                    const auto number = std::to_string(i);
                    if (std::ranges::find(m_selection.cars, slot.model) == m_selection.cars.end())
                    {
                        add(EntryCarNotInCars, Error, ShellSection::EntryList, {number, slot.model});
                    }
                    else if (const auto* car = find_car(slot.model); car && !slot.skin.empty() &&
                                                                     std::ranges::find(car->skins, slot.skin, &library::Skin::id) == car->skins.end())
                    {
                        add(SkinMissing, Warning, ShellSection::EntryList, {number, slot.model, slot.skin});
                    }
                    for (const auto& guid : slot.guids)
                    {
                        if (!guid.empty() && !is_valid_steam64_guid(guid))
                        {
                            add(InvalidEntryGuid, Warning, ShellSection::EntryList, {number, guid});
                        }
                    }
                }
                for (const auto& car : m_selection.cars)
                {
                    if (std::ranges::find(m_slots, car, &EntrySlot::model) == m_slots.end())
                    {
                        add(CarWithoutSlot, Warning, ShellSection::EntryList, {car});
                    }
                }

                const auto clients = max_clients();
                const auto slots = static_cast<int>(m_slots.size());
                if (m_layout && m_layout->pitboxes > 0)
                {
                    if (slots > m_layout->pitboxes)
                    {
                        add(PitboxOverflow, Error, ShellSection::EntryList,
                            {std::to_string(slots), std::to_string(m_layout->pitboxes), m_layout->name});
                    }
                    if (clients && *clients > m_layout->pitboxes)
                    {
                        add(MaxClientsAbovePitboxes, Warning, ShellSection::Server,
                            {std::to_string(*clients), std::to_string(m_layout->pitboxes)});
                    }
                }
                if (clients && slots > 0)
                {
                    if (*clients < slots)
                    {
                        add(MaxClientsBelowSlots, Warning, ShellSection::Server, {std::to_string(*clients), std::to_string(slots)});
                    }
                    else if (*clients > slots)
                    {
                        add(MaxClientsAboveSlots, Warning, ShellSection::Server, {std::to_string(*clients), std::to_string(slots)});
                    }
                }
            }

            // The same plan the Runtime Stage and Server Package use, so preflight reports exactly
            // the files staging would miss.
            void check_checksum_files()
            {
                if (!m_context.game_root)
                {
                    return;
                }
                const auto platform = m_context.target == PreflightTarget::ExportLinux ? ServerPlatform::Linux : ServerPlatform::Windows;
                const auto plan = plan_server_package(m_config, *m_context.game_root, platform);
                const bool track_installed = find_track(m_selection.track) != nullptr;
                for (const auto& gap : plan.gaps)
                {
                    const auto expected = path_text(gap.expected);
                    switch (gap.kind)
                    {
                    case StageGapKind::CarData:
                        if (find_car(gap.content_id)) // a car that is not installed is reported once, above
                        {
                            add(MissingCarData, Error, ShellSection::TrackAndCars, {gap.content_id, expected});
                        }
                        break;
                    case StageGapKind::TrackSurfaces:
                        if (track_installed)
                        {
                            add(MissingTrackSurfaces, Error, ShellSection::TrackAndCars, {gap.content_id, expected});
                        }
                        break;
                    case StageGapKind::TrackModels:
                        if (track_installed)
                        {
                            add(MissingTrackModels, Warning, ShellSection::TrackAndCars, {gap.content_id, expected});
                        }
                        break;
                    case StageGapKind::SystemSurfaces:
                        add(MissingSystemSurfaces, Error, ShellSection::TrackAndCars, {expected});
                        break;
                    case StageGapKind::ServerBinary:
                        add(MissingServerBinary, Error, ShellSection::Dashboard, {expected});
                        break;
                    }
                }
            }

            void check_sessions()
            {
                const detail::IniText ini{m_config.server_cfg};
                bool any = false;
                for (const auto section : {"BOOK", "PRACTICE", "QUALIFY"})
                {
                    if (!ini.has_section(section))
                    {
                        continue;
                    }
                    any = true;
                    if (detail::get_int(ini, section, "TIME", 0) <= 0)
                    {
                        add(SessionWithoutDuration, Error, ShellSection::Sessions, {section});
                    }
                }
                if (ini.has_section("RACE"))
                {
                    any = true;
                    if (detail::get_int(ini, "RACE", "LAPS", 0) <= 0 && detail::get_int(ini, "RACE", "TIME", 0) <= 0)
                    {
                        add(RaceWithoutLength, Error, ShellSection::Sessions);
                    }
                }
                if (!any)
                {
                    add(NoSessions, Error, ShellSection::Sessions);
                }
                if (ini.has_section("BOOK") && detail::get_int(ini, "SERVER", "PICKUP_MODE_ENABLED", 1) != 0)
                {
                    add(BookingIgnoredInPickupMode, Warning, ShellSection::Sessions);
                }
                if (!ini.has_section("WEATHER_0"))
                {
                    add(NoWeather, Warning, ShellSection::Conditions);
                }
            }

            void check_csp()
            {
                const auto options = IniDocument::parse(m_config.csp_extra_options);
                for (const auto& rule : csp_rules())
                {
                    const auto value = options.get(rule.section, rule.key);
                    if (value && !is_valid_csp_value(rule, without_comment(*value)))
                    {
                        add(InvalidCspOption, Warning, ShellSection::CspExtensions,
                            {std::string{rule.section}, std::string{rule.key}, std::string{without_comment(*value)}});
                    }
                }

                if (m_config.cm_content.find_first_not_of(" \t\r\n") == std::string::npos)
                {
                    return;
                }
                const auto json = nlohmann::json::parse(m_config.cm_content, nullptr, false);
                if (json.is_discarded() || !json.is_object())
                {
                    add(MalformedContentJson, Warning, ShellSection::CspExtensions);
                    return;
                }
                for (const auto& link : read_mod_download_links(m_config.cm_content, m_selection))
                {
                    if (!link.url.empty() && !is_valid_download_url(link.url))
                    {
                        add(InvalidDownloadLink, Warning, ShellSection::CspExtensions, {link.id, link.url});
                    }
                }
            }

            void check_blacklist()
            {
                const auto blacklist = Blacklist::parse(m_config.blacklist);
                for (const auto& entry : blacklist.entries())
                {
                    if (!is_valid_steam64_guid(entry))
                    {
                        add(InvalidBlacklistEntry, Warning, ShellSection::Server, {entry});
                    }
                }
            }

            const PresetConfig& m_config;
            const PreflightContext& m_context;
            IniDocument m_server;
            ContentSelection m_selection;
            std::vector<EntrySlot> m_slots;
            const library::TrackLayout* m_layout = nullptr;
            std::vector<PreflightIssue> m_issues;
        };

        // Keeps Winsock initialised for the duration of a probe.
        class WinsockSession
        {
        public:
            WinsockSession() { m_ok = ::WSAStartup(MAKEWORD(2, 2), &m_data) == 0; }
            ~WinsockSession()
            {
                if (m_ok)
                {
                    ::WSACleanup();
                }
            }
            WinsockSession(const WinsockSession&) = delete;
            WinsockSession& operator=(const WinsockSession&) = delete;
            [[nodiscard]] bool ok() const noexcept { return m_ok; }

        private:
            WSADATA m_data{};
            bool m_ok = false;
        };
    }

    std::size_t PreflightReport::errors() const noexcept
    {
        return static_cast<std::size_t>(std::ranges::count(issues, Error, &PreflightIssue::severity));
    }

    std::size_t PreflightReport::warnings() const noexcept
    {
        return static_cast<std::size_t>(std::ranges::count(issues, Warning, &PreflightIssue::severity));
    }

    PreflightReport run_preflight(const PresetConfig& config, const PreflightContext& context)
    {
        return Checker{config, context}.run();
    }

    std::string_view preflight_message_key(PreflightRule rule) noexcept
    {
        const auto it = std::ranges::find(kRules, rule, &RuleInfo::rule);
        return it == kRules.end() ? std::string_view{} : it->key;
    }

    std::span<const PreflightRule> preflight_rules() noexcept
    {
        return kAllRules;
    }

    namespace
    {
        // The OS socket tables list every local listener, including sockets a bind probe can
        // coexist with (acServer's own listeners let a plain bind on the same port succeed).
        template <typename Table, typename Row>
        bool listed_in_table(ULONG family, bool udp, std::uint16_t port)
        {
            std::vector<std::byte> buffer(16 * 1024);
            for (int attempt = 0; attempt < 4; ++attempt)
            {
                auto size = static_cast<DWORD>(buffer.size());
                const auto result = udp ? ::GetExtendedUdpTable(buffer.data(), &size, FALSE, family, UDP_TABLE_OWNER_PID, 0)
                                        : ::GetExtendedTcpTable(buffer.data(), &size, FALSE, family, TCP_TABLE_OWNER_PID_LISTENER, 0);
                if (result == ERROR_INSUFFICIENT_BUFFER)
                {
                    buffer.resize(size + 4096);
                    continue;
                }
                if (result != NO_ERROR)
                {
                    return false;
                }
                const auto* table = reinterpret_cast<const Table*>(buffer.data());
                const auto* rows = reinterpret_cast<const Row*>(table->table);
                for (DWORD i = 0; i < table->dwNumEntries; ++i)
                {
                    if (ntohs(static_cast<u_short>(rows[i].dwLocalPort)) == port)
                    {
                        return true;
                    }
                }
                return false;
            }
            return false;
        }

        bool listed_as_listener(PortProtocol protocol, std::uint16_t port)
        {
            if (protocol == PortProtocol::Udp)
            {
                return listed_in_table<MIB_UDPTABLE_OWNER_PID, MIB_UDPROW_OWNER_PID>(AF_INET, true, port) ||
                       listed_in_table<MIB_UDP6TABLE_OWNER_PID, MIB_UDP6ROW_OWNER_PID>(AF_INET6, true, port);
            }
            return listed_in_table<MIB_TCPTABLE_OWNER_PID, MIB_TCPROW_OWNER_PID>(AF_INET, false, port) ||
                   listed_in_table<MIB_TCP6TABLE_OWNER_PID, MIB_TCP6ROW_OWNER_PID>(AF_INET6, false, port);
        }
    }

    bool is_os_port_in_use(PortProtocol protocol, std::uint16_t port)
    {
        if (listed_as_listener(protocol, port))
        {
            return true;
        }
        const WinsockSession winsock;
        if (!winsock.ok())
        {
            return false;
        }
        const bool udp = protocol == PortProtocol::Udp;
        const auto socket = ::socket(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM, udp ? IPPROTO_UDP : IPPROTO_TCP);
        if (socket == INVALID_SOCKET)
        {
            return false;
        }
        // Exclusive use: the bind fails when any other socket holds the port, on any address.
        BOOL exclusive = TRUE;
        ::setsockopt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_port = htons(port);
        const bool failed = ::bind(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR;
        const auto error = failed ? ::WSAGetLastError() : 0;
        const bool in_use = error == WSAEADDRINUSE || error == WSAEACCES;
        ::closesocket(socket);
        return in_use;
    }
}
