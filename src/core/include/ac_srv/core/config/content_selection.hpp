#pragma once

#include <ac_srv/core/library/mod_library.hpp>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // The Track & Cars choice of a Server Preset, as stored in server_cfg.ini [SERVER].
    struct ContentSelection
    {
        std::string track;                    // TRACK, without a CSP "csp/<version>/../" prefix
        std::string config_track;             // CONFIG_TRACK: Track Layout id, empty for the default layout
        std::vector<std::string> cars;        // CARS, semicolon-separated Car ids
        std::vector<std::string> legal_tyres; // LEGAL_TYRES, semicolon-separated compound short names

        bool operator==(const ContentSelection&) const = default;
    };

    [[nodiscard]] ContentSelection read_content_selection(std::string_view server_cfg);

    // server_cfg.ini with the selection written to [SERVER]. Only lines whose value changes are
    // rewritten; missing keys are added at the end of [SERVER]; everything else, including a CSP
    // minimum-version prefix of TRACK, is kept as it was.
    [[nodiscard]] std::string write_content_selection(std::string_view server_cfg, const ContentSelection& selection);

    // The parts of a selection the Mod Library does not (or no longer) provide. Pickers highlight
    // these instead of silently dropping them.
    struct MissingContent
    {
        bool track = false;                   // TRACK is not installed
        bool layout = false;                  // TRACK is installed but has no such CONFIG_TRACK layout
        std::vector<std::string> cars;        // selected Car ids that are not installed
        std::vector<std::string> legal_tyres; // legal compounds no installed selected car offers

        [[nodiscard]] bool any() const { return track || layout || !cars.empty() || !legal_tyres.empty(); }
    };

    [[nodiscard]] MissingContent find_missing_content(const ContentSelection& selection,
                                                      std::span<const library::Car> cars,
                                                      std::span<const library::Track> tracks);
}
