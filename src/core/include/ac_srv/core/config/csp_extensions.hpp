#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace ac_srv::core
{
    // CSP Extension settings of a Server Preset that live outside csp_extra_options.ini's free
    // text: the minimum CSP version and core options Custom Shaders Patch reads from the
    // server_cfg.ini TRACK value, and the structured csp_extra_options.ini rules.

    // ---- Minimum CSP version and core options in TRACK ----------------------------------

    // Core option bits CSP reads from the TRACK prefix.
    inline constexpr std::uint64_t kCspCustomCarPhysics = 1;   // extended (custom) car physics
    inline constexpr std::uint64_t kCspCustomTrackPhysics = 2; // extended (custom) track physics
    inline constexpr std::uint64_t kCspHidePitCrew = 4;        // hide the pit crew

    // The CSP requirement of a server: clients need at least `min_version` (a CSP build number,
    // e.g. 2144 for CSP 0.1.79) to join, with the core options enabled.
    struct CspRequirement
    {
        std::uint32_t min_version = 0; // 0 = no minimum CSP version
        std::uint64_t options = 0;     // kCsp* bits; unknown bits are kept

        [[nodiscard]] bool required() const noexcept { return min_version != 0 || options != 0; }

        [[nodiscard]] bool custom_car_physics() const noexcept { return (options & kCspCustomCarPhysics) != 0; }
        [[nodiscard]] bool custom_track_physics() const noexcept { return (options & kCspCustomTrackPhysics) != 0; }
        [[nodiscard]] bool hide_pit_crew() const noexcept { return (options & kCspHidePitCrew) != 0; }
        void set_custom_car_physics(bool on) noexcept { set_option(kCspCustomCarPhysics, on); }
        void set_custom_track_physics(bool on) noexcept { set_option(kCspCustomTrackPhysics, on); }
        void set_hide_pit_crew(bool on) noexcept { set_option(kCspHidePitCrew, on); }

        friend bool operator==(const CspRequirement&, const CspRequirement&) = default;

    private:
        void set_option(std::uint64_t bit, bool on) noexcept { options = on ? (options | bit) : (options & ~bit); }
    };

    // A server_cfg.ini TRACK value: the Track id, optionally behind the CSP prefix
    // "csp/<min_version>/../<track>" or "csp/<min_version>/../<options>/../<track>".
    // <options> is the option bits written with the digits
    // "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-" (A = 0, B = 1, ...),
    // six bits per digit, least significant digit first.
    struct CspTrack
    {
        std::string track; // Track id
        CspRequirement requirement;

        [[nodiscard]] static CspTrack parse(std::string_view track_value);
        [[nodiscard]] std::string render() const;

        friend bool operator==(const CspTrack&, const CspTrack&) = default;
    };

    [[nodiscard]] CspRequirement read_csp_requirement(std::string_view server_cfg);

    // server_cfg.ini with the requirement encoded in [SERVER] TRACK. The Track id, every other
    // key and TRACK itself (when the requirement does not change) are kept as written.
    [[nodiscard]] std::string write_csp_requirement(std::string_view server_cfg, const CspRequirement& requirement);
}
