#pragma once

#include <ac_srv/core/config/content_selection.hpp>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // Mod Download Links of a Server Preset, stored as Content Manager's cm_content/content.json
    // (the AC Server Wrapper format), so Content Manager clients can install a missing Car or
    // Track before joining:
    //
    //   { "cars": { "<car id>": { "version": "1.0", "url": "https://..." }, ... },
    //     "track": { "id": "<track id>", "url": "https://..." } }
    //
    // Entries may also carry "file" (a package shipped in cm_content/), "skins" and a top-level
    // "weather" map; those and any other keys survive every edit. "id" on the track entry records
    // which Track the link is for, so a link never follows the preset to another Track.

    enum class ModContentKind
    {
        Car,
        Track,
    };

    struct ModDownloadLink
    {
        ModContentKind kind = ModContentKind::Car;
        std::string id;      // Car or Track id
        std::string url;     // empty = no link
        std::string version; // optional version Content Manager compares with the installed one

        friend bool operator==(const ModDownloadLink&, const ModDownloadLink&) = default;
    };

    // One link for the selected Track (when there is one), then one per selected Car in CARS
    // order, filled from content.json. A content.json that does not parse yields empty links.
    [[nodiscard]] std::vector<ModDownloadLink> read_mod_download_links(std::string_view cm_content,
                                                                       const ContentSelection& selection);

    // content.json with the links merged in: url and version are set, or removed when empty, and
    // an entry left empty is dropped. Everything else is kept. Returns "" when no entry remains in
    // an empty file. Throws std::invalid_argument when `cm_content` is not a JSON object.
    [[nodiscard]] std::string write_mod_download_links(std::string_view cm_content, std::span<const ModDownloadLink> links);

    // An absolute http:// or https:// URL with a host and no spaces or quotes.
    [[nodiscard]] bool is_valid_download_url(std::string_view url);

    // The content.json to deploy with the preset: only the selected Cars and Track that have a
    // "url" or "file", without the application's track "id". "" when nothing is offered or the
    // file does not parse.
    [[nodiscard]] std::string cm_content_for(std::string_view cm_content, const ContentSelection& selection);
}
