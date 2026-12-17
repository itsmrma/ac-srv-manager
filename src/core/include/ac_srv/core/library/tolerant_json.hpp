#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core::library
{
    // Result of turning real-world Assetto Corsa metadata bytes (ui_car.json,
    // ui_track.json, ui_skin.json, ...) into strict UTF-8 JSON text.
    struct SanitizedJson
    {
        std::string text;                     // strict JSON, UTF-8, no BOM
        std::vector<std::string> diagnostics; // non-fatal repairs that were applied
    };

    // Repairs the defects commonly found in Kunos and community metadata files:
    // UTF-8/UTF-16 byte order marks, raw control characters (e.g. literal newlines)
    // and stray backslashes inside string literals, // and /* */ comments, trailing
    // commas, and legacy Windows-1252 encoded text. Never throws on malformed input.
    [[nodiscard]] SanitizedJson sanitize_ac_json(std::string_view raw);
}
