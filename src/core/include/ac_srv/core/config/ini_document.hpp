#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // A lossless, order-preserving INI document (server_cfg.ini, entry_list.ini,
    // csp_extra_options.ini).
    //
    // render() reproduces the parsed text byte for byte: comments, blank lines, spacing,
    // line endings, a UTF-8 BOM and keys the application does not model all survive.
    // set() rewrites only the line holding the key, or inserts one line when the key is new,
    // so a round trip through the UI never loses hand-made edits.
    //
    // Section and key names match case-insensitively; keys before the first section belong
    // to the section named "". Values are trimmed of surrounding spaces and tabs.
    class IniDocument
    {
    public:
        [[nodiscard]] static IniDocument parse(std::string_view text);
        [[nodiscard]] std::string render() const;

        // The value of the first matching key, if the key exists.
        [[nodiscard]] std::optional<std::string> get(std::string_view section, std::string_view key) const;

        // Replaces the value of the first matching key, or adds `KEY=value` at the end of the
        // section (appending the section when needed). Line breaks in `value` become spaces.
        void set(std::string_view section, std::string_view key, std::string_view value);

    private:
        struct Line
        {
            std::string text;
            std::string eol; // "\n", "\r\n", or "" for a last line without terminator
        };

        [[nodiscard]] std::string_view default_eol() const;

        std::string m_bom;
        std::vector<Line> m_lines;
    };
}
