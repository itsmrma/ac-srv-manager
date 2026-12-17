#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ac_srv::core::detail
{
    // Line-preserving editor for server_cfg.ini text used by the Session Schedule,
    // Weather & Grip and Realism & Rules codecs.
    //
    // Every line that is not explicitly changed (comments, blank lines, spacing, unknown keys,
    // line endings, a UTF-8 BOM) is rendered back byte for byte. Section and key names match
    // case-insensitively; values are trimmed of surrounding spaces and tabs.
    class IniText
    {
    public:
        explicit IniText(std::string_view text);

        [[nodiscard]] std::string str() const;

        [[nodiscard]] bool has_section(std::string_view section) const;
        // Section names in file order, as written.
        [[nodiscard]] std::vector<std::string> section_names() const;

        [[nodiscard]] std::optional<std::string> get(std::string_view section, std::string_view key) const;
        // The key/value pairs of a section, in file order (first occurrence of each key).
        [[nodiscard]] std::vector<std::pair<std::string, std::string>> entries(std::string_view section) const;

        // Rewrites the first matching key line in place, or adds `KEY=value` after the last
        // entry of the section, appending the section when it does not exist.
        void set(std::string_view section, std::string_view key, std::string_view value);
        // Same as set(), but leaves an absent key absent while `value` equals the value
        // acServer.exe uses when the key is missing.
        void set_unless_default(std::string_view section, std::string_view key, std::string_view value,
                                std::string_view absent_default);
        // Removes every line holding the key.
        void erase(std::string_view section, std::string_view key);
        // Removes the section header, its lines and the blank lines that separated it.
        void remove_section(std::string_view section);

    private:
        struct Line
        {
            std::string text;
            std::string eol;
        };

        // [header index, end index) of the first section with this name; header is npos for "".
        [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> find_section(std::string_view section) const;
        [[nodiscard]] std::string_view default_eol() const;

        std::string m_bom;
        std::vector<Line> m_lines;
    };

    // Integer value of a key; `fallback` when absent or not an integer.
    [[nodiscard]] int get_int(const IniText& ini, std::string_view section, std::string_view key, int fallback);
}
