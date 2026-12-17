#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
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

        // Same as set(), but leaves an absent key absent while `value` equals the value
        // acServer.exe uses when the key is missing.
        void set_unless_default(std::string_view section, std::string_view key, std::string_view value,
                                std::string_view absent_default);

        // Integer value of a key; `fallback` when absent, empty or not an integer.
        [[nodiscard]] int get_int(std::string_view section, std::string_view key, int fallback) const;

        [[nodiscard]] bool has_section(std::string_view section) const;
        // Section names in file order, as written.
        [[nodiscard]] std::vector<std::string> section_names() const;
        // The key/value pairs of the first section with this name, in file order (first
        // occurrence of each key).
        [[nodiscard]] std::vector<std::pair<std::string, std::string>> entries(std::string_view section) const;

        // Removes every line holding the key from the first section with this name.
        void erase(std::string_view section, std::string_view key);
        // Removes every section with this name: its header, its lines and the blank lines that
        // separated it from its neighbours.
        void remove_section(std::string_view section);

    private:
        struct Line
        {
            std::string text;
            std::string eol; // "\n", "\r\n", or "" for a last line without terminator
        };

        // [header index, end index) of the first section with this name; header is npos for "".
        [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> find_section(std::string_view section) const;
        [[nodiscard]] std::string_view default_eol() const;

        std::string m_bom;
        std::vector<Line> m_lines;
    };
}
