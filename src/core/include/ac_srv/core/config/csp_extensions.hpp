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

    // ---- Structured csp_extra_options.ini rules --------------------------------------------

    // csp_extra_options.ini is the CSP server extra options file (Content Manager appends it,
    // encoded, to the Welcome Message). The structured rules below edit it in place: the raw
    // text stays the source of truth, so custom sections, unknown keys and comments survive and
    // a raw edit is what the structured controls show next.

    enum class CspRuleGroup
    {
        Racing,         // wrong way, back to pits, lap validity
        PitLane,        // pit speed limiter and speeding penalties
        Weather,        // rain physics
        ChatAndVisuals, // chat and on-screen helpers
    };

    enum class CspRuleKind
    {
        Toggle,  // "0" or "1"
        Choice,  // one of `choices`; the empty value removes the key
        Integer, // decimal integer within [min, max]
    };

    struct CspRuleChoice
    {
        std::string_view value;
        std::string_view label_resource_key; // Strings/<lang>/Resources.resw
    };

    struct CspRule
    {
        std::string_view section; // csp_extra_options.ini section
        std::string_view key;
        CspRuleGroup group;
        CspRuleKind kind;
        std::string_view default_value; // what CSP uses when the key is absent
        std::int64_t min{};             // Integer only
        std::int64_t max{};             // Integer only
        std::span<const CspRuleChoice> choices; // Choice only
        std::string_view label_resource_key;
        std::string_view description_resource_key;
    };

    // The rules in display order, grouped.
    [[nodiscard]] std::span<const CspRule> csp_rules() noexcept;

    // nullptr when section/key (matched case-insensitively) is not a structured CSP rule.
    [[nodiscard]] const CspRule* find_csp_rule(std::string_view section, std::string_view key) noexcept;

    [[nodiscard]] bool is_valid_csp_value(const CspRule& rule, std::string_view value);

    // The rule's value in csp_extra_options.ini (an inline "; comment" ignored), or its default
    // when the key is absent or invalid.
    [[nodiscard]] std::string csp_rule_value(std::string_view csp_extra_options, const CspRule& rule);

    // csp_extra_options.ini with the rule set to `value`, in place; nothing else changes. An absent
    // key stays absent while `value` is the default, and an empty Choice value removes the key.
    // Throws std::invalid_argument for an invalid value.
    [[nodiscard]] std::string set_csp_rule(std::string_view csp_extra_options, const CspRule& rule, std::string_view value);

    // ---- Delivery to clients --------------------------------------------------------------

    // The Welcome Message acServer.exe should send so CSP clients receive csp_extra_options.ini:
    // the message followed by 32 tabs, "$CSP0:" and the INI text as a zlib stream in base64
    // (without padding). acServer.exe never reads csp_extra_options.ini itself, and clients without
    // CSP don't show the hidden part. Returns the message unchanged when there are no options.
    [[nodiscard]] std::string welcome_message_with_csp_options(std::string_view welcome_message,
                                                               std::string_view csp_extra_options);
}
