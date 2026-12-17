#pragma once

#include <ac_srv/core/library/mod_library.hpp>
#include <ac_srv/core/preset_store.hpp>
#include <ac_srv/core/shell_sections.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // Preflight Check: validation of a Server Preset before it is launched or exported. Errors block
    // (acServer would fail or reject clients); warnings point at likely mistakes.

    enum class PreflightSeverity
    {
        Error,
        Warning,
    };

    enum class PreflightRule
    {
        // General & Network
        InvalidSetting,         // {0} key, {1} value
        PortClash,              // {0} key, {1} other key, {2} port: two listeners of one preset
        PresetPortConflict,     // {0} key, {1} port, {2} preset name: Error when that preset runs
        OsPortInUse,            // {0} key, {1} port, {2} "UDP"/"TCP"
        // Track & Cars, Entry List
        TrackNotSelected,
        TrackMissing,           // {0} track
        LayoutMissing,          // {0} track, {1} layout
        CarMissing,             // {0} car
        NoCars,
        EmptyEntryList,
        EntryCarNotInCars,      // {0} slot number, {1} car
        SkinMissing,            // {0} slot number, {1} car, {2} skin
        CarWithoutSlot,         // {0} car
        InvalidEntryGuid,       // {0} slot number, {1} GUID
        PitboxOverflow,         // {0} entry slots, {1} pitboxes, {2} layout name
        MaxClientsAbovePitboxes, // {0} MAX_CLIENTS, {1} pitboxes
        MaxClientsBelowSlots,   // {0} MAX_CLIENTS, {1} entry slots
        MaxClientsAboveSlots,   // {0} MAX_CLIENTS, {1} entry slots
        // Checksum files and server binary
        MissingCarData,         // {0} car, {1} expected file
        MissingTrackSurfaces,   // {0} track, {1} expected file
        MissingTrackModels,     // {0} track, {1} expected file
        MissingSystemSurfaces,  // {0} expected file
        MissingServerBinary,    // {0} expected file
        // Sessions & Conditions
        NoSessions,
        SessionWithoutDuration, // {0} session section (PRACTICE, QUALIFY, BOOK)
        RaceWithoutLength,
        BookingIgnoredInPickupMode,
        NoWeather,
        // CSP Extensions
        MalformedCspTrack,      // {0} TRACK value
        InvalidCspOption,       // {0} section, {1} key, {2} value
        InvalidDownloadLink,    // {0} Car or Track id, {1} URL
        MalformedContentJson,
        // Blacklist
        InvalidBlacklistEntry,  // {0} entry
    };

    struct PreflightIssue
    {
        PreflightRule rule;
        PreflightSeverity severity;
        ShellSection section;           // where the user fixes it
        std::vector<std::string> args;  // fills {0}, {1}, ... of the rule's message

        friend bool operator==(const PreflightIssue&, const PreflightIssue&) = default;
    };

    struct PreflightReport
    {
        std::vector<PreflightIssue> issues; // errors first, then warnings, each in rule order

        [[nodiscard]] std::size_t errors() const noexcept;
        [[nodiscard]] std::size_t warnings() const noexcept;
        [[nodiscard]] bool blocking() const noexcept { return errors() != 0; }
    };

    // What the check prepares for: a local launch also checks ports; exports check the target's binary.
    enum class PreflightTarget
    {
        Launch,
        ExportWindows,
        ExportLinux,
    };

    enum class PortProtocol
    {
        Udp,
        Tcp,
    };

    // Another Server Preset, for cross-preset port checks.
    struct PeerPreset
    {
        std::string id;
        std::string name;
        std::string server_cfg;
        bool running = false; // a Server Instance of it is live
    };

    // True when the OS reports the port taken for the protocol.
    using PortProbe = std::function<bool(PortProtocol, std::uint16_t)>;

    struct PreflightContext
    {
        PreflightTarget target = PreflightTarget::Launch;
        std::optional<std::filesystem::path> game_root; // no Game Root: checksum checks are skipped
        std::span<const library::Car> cars;              // the Mod Library
        std::span<const library::Track> tracks;
        std::span<const PeerPreset> peers;               // the other presets (Launch only)
        PortProbe port_in_use;                           // Launch only; empty = no OS port check
    };

    [[nodiscard]] PreflightReport run_preflight(const PresetConfig& config, const PreflightContext& context);

    // Resource key of the rule's message (Strings/<lang>/Resources.resw), with {0}.. placeholders.
    [[nodiscard]] std::string_view preflight_message_key(PreflightRule rule) noexcept;

    // Every rule, for resource and UI checks.
    [[nodiscard]] std::span<const PreflightRule> preflight_rules() noexcept;

    // Whether a local listener on `port` (all interfaces) would fail to bind because another
    // socket already holds it.
    [[nodiscard]] bool is_os_port_in_use(PortProtocol protocol, std::uint16_t port);
}
