#include <ac_srv/core/config/ini_document.hpp>

#include <algorithm>

namespace ac_srv::core
{
    namespace
    {
        constexpr std::string_view kUtf8Bom = "\xEF\xBB\xBF";

        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t");
            if (first == std::string_view::npos)
            {
                return {};
            }
            return text.substr(first, text.find_last_not_of(" \t") - first + 1);
        }

        bool equals_ignore_case(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
                return lower(x) == lower(y);
            });
        }

        // "[NAME]" (surrounding spaces allowed) -> "NAME"; anything else -> nullopt.
        std::optional<std::string_view> section_of(std::string_view line)
        {
            const auto text = trim(line);
            if (text.size() < 2 || text.front() != '[')
            {
                return std::nullopt;
            }
            const auto close = text.find(']');
            if (close == std::string_view::npos)
            {
                return std::nullopt;
            }
            return trim(text.substr(1, close - 1));
        }

        bool is_comment(std::string_view line)
        {
            const auto text = trim(line);
            return !text.empty() && (text.front() == ';' || text.front() == '#');
        }

        // The key of a "KEY=value" line, or nullopt for comments, headers and other lines.
        std::optional<std::string_view> key_of(std::string_view line)
        {
            if (is_comment(line) || section_of(line))
            {
                return std::nullopt;
            }
            const auto eq = line.find('=');
            if (eq == std::string_view::npos)
            {
                return std::nullopt;
            }
            const auto key = trim(line.substr(0, eq));
            if (key.empty())
            {
                return std::nullopt;
            }
            return key;
        }

        std::string single_line(std::string_view value)
        {
            std::string result;
            result.reserve(value.size());
            for (std::size_t i = 0; i < value.size(); ++i)
            {
                if (value[i] == '\r' || value[i] == '\n')
                {
                    if (value[i] == '\r' && i + 1 < value.size() && value[i + 1] == '\n')
                    {
                        ++i;
                    }
                    result += ' ';
                    continue;
                }
                result += value[i];
            }
            return result;
        }
    }

    IniDocument IniDocument::parse(std::string_view text)
    {
        IniDocument doc;
        if (text.starts_with(kUtf8Bom))
        {
            doc.m_bom = kUtf8Bom;
            text.remove_prefix(kUtf8Bom.size());
        }
        while (!text.empty())
        {
            const auto end = text.find('\n');
            if (end == std::string_view::npos)
            {
                doc.m_lines.push_back({std::string{text}, ""});
                break;
            }
            auto line = text.substr(0, end);
            const bool crlf = line.ends_with('\r');
            if (crlf)
            {
                line.remove_suffix(1);
            }
            doc.m_lines.push_back({std::string{line}, crlf ? "\r\n" : "\n"});
            text.remove_prefix(end + 1);
        }
        return doc;
    }

    std::string IniDocument::render() const
    {
        std::string text = m_bom;
        for (const auto& line : m_lines)
        {
            text += line.text;
            text += line.eol;
        }
        return text;
    }

    std::optional<std::string> IniDocument::get(std::string_view section, std::string_view key) const
    {
        std::string_view current;
        for (const auto& line : m_lines)
        {
            if (const auto header = section_of(line.text))
            {
                current = *header;
                continue;
            }
            if (const auto name = key_of(line.text); name && equals_ignore_case(current, section) && equals_ignore_case(*name, key))
            {
                return std::string{trim(std::string_view{line.text}.substr(line.text.find('=') + 1))};
            }
        }
        return std::nullopt;
    }

    void IniDocument::set(std::string_view section, std::string_view key, std::string_view value)
    {
        const auto clean = single_line(trim(value));

        // Locate the key, or else the last non-blank line of the section (insertion point).
        // Keys before the first header form the section named "".
        bool in_section = section.empty();
        bool section_found = section.empty();
        std::optional<std::size_t> insert_after;
        for (std::size_t i = 0; i < m_lines.size(); ++i)
        {
            auto& line = m_lines[i];
            if (const auto header = section_of(line.text))
            {
                in_section = equals_ignore_case(*header, section);
                if (in_section)
                {
                    section_found = true;
                    insert_after = i;
                }
                continue;
            }
            if (!in_section)
            {
                continue;
            }
            if (const auto name = key_of(line.text); name && equals_ignore_case(*name, key))
            {
                // Keep everything up to the value: indentation, key spelling, " = " spacing.
                const auto eq = line.text.find('=');
                const auto value_start = line.text.find_first_not_of(" \t", eq + 1);
                line.text = line.text.substr(0, value_start == std::string::npos ? line.text.size() : value_start) + clean;
                return;
            }
            if (!trim(line.text).empty())
            {
                insert_after = i;
            }
        }

        const std::string eol{default_eol()};
        if (!m_lines.empty() && m_lines.back().eol.empty())
        {
            m_lines.back().eol = eol;
        }
        Line entry{std::string{key} + "=" + clean, eol};

        if (!section_found)
        {
            if (!m_lines.empty() && !trim(m_lines.back().text).empty())
            {
                m_lines.push_back({"", eol});
            }
            m_lines.push_back({"[" + std::string{section} + "]", eol});
            m_lines.push_back(std::move(entry));
            return;
        }
        const auto position = insert_after ? *insert_after + 1 : 0;
        m_lines.insert(m_lines.begin() + static_cast<std::ptrdiff_t>(position), std::move(entry));
    }

    std::string_view IniDocument::default_eol() const
    {
        for (const auto& line : m_lines)
        {
            if (!line.eol.empty())
            {
                return line.eol;
            }
        }
        return "\n";
    }
}
