#include <ac_srv/core/config/ini_document.hpp>

#include <algorithm>
#include <charconv>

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

    std::optional<std::pair<std::size_t, std::size_t>> IniDocument::find_section(std::string_view section) const
    {
        std::optional<std::size_t> header;
        bool in_section = section.empty();
        for (std::size_t i = 0; i < m_lines.size(); ++i)
        {
            const auto name = section_of(m_lines[i].text);
            if (!name)
            {
                continue;
            }
            if (in_section)
            {
                return std::pair{header ? *header : std::string_view::npos, i};
            }
            if (equals_ignore_case(*name, section))
            {
                in_section = true;
                header = i;
            }
        }
        if (!in_section)
        {
            return std::nullopt;
        }
        return std::pair{header ? *header : std::string_view::npos, m_lines.size()};
    }

    bool IniDocument::has_section(std::string_view section) const
    {
        return find_section(section).has_value();
    }

    std::vector<std::string> IniDocument::section_names() const
    {
        std::vector<std::string> names;
        for (const auto& line : m_lines)
        {
            if (const auto name = section_of(line.text))
            {
                names.emplace_back(*name);
            }
        }
        return names;
    }

    std::vector<std::pair<std::string, std::string>> IniDocument::entries(std::string_view section) const
    {
        std::vector<std::pair<std::string, std::string>> result;
        const auto range = find_section(section);
        if (!range)
        {
            return result;
        }
        const auto first = range->first == std::string_view::npos ? 0 : range->first + 1;
        for (auto i = first; i < range->second; ++i)
        {
            const auto k = key_of(m_lines[i].text);
            if (!k || std::ranges::any_of(result, [&](const auto& entry) { return equals_ignore_case(entry.first, *k); }))
            {
                continue;
            }
            const auto& text = m_lines[i].text;
            result.emplace_back(std::string{*k}, std::string{trim(std::string_view{text}.substr(text.find('=') + 1))});
        }
        return result;
    }

    void IniDocument::set_unless_default(std::string_view section, std::string_view key, std::string_view value,
                                         std::string_view absent_default)
    {
        if (get(section, key) || value != absent_default)
        {
            set(section, key, value);
        }
    }

    int IniDocument::get_int(std::string_view section, std::string_view key, int fallback) const
    {
        const auto value = get(section, key);
        if (!value || value->empty())
        {
            return fallback;
        }
        int result = 0;
        const auto* first = value->data();
        const auto* last = value->data() + value->size();
        if (*first == '+')
        {
            ++first;
        }
        const auto [ptr, ec] = std::from_chars(first, last, result);
        if (ec != std::errc{} || ptr != last)
        {
            return fallback;
        }
        return result;
    }

    void IniDocument::erase(std::string_view section, std::string_view key)
    {
        const auto range = find_section(section);
        if (!range)
        {
            return;
        }
        const auto first = range->first == std::string_view::npos ? 0 : range->first + 1;
        for (auto i = range->second; i > first; --i)
        {
            const auto k = key_of(m_lines[i - 1].text);
            if (k && equals_ignore_case(*k, key))
            {
                m_lines.erase(m_lines.begin() + static_cast<std::ptrdiff_t>(i - 1));
            }
        }
    }

    void IniDocument::remove_section(std::string_view section)
    {
        while (true)
        {
            const auto range = find_section(section);
            if (!range || range->first == std::string_view::npos)
            {
                return;
            }
            // The section's own trailing blank lines keep separating its neighbours; the blank
            // lines in front of it go with it. The first section of a file takes its trailing
            // blank lines along instead.
            auto begin = range->first;
            while (begin > 0 && trim(m_lines[begin - 1].text).empty())
            {
                --begin;
            }
            auto end = range->second;
            if (begin == 0)
            {
                while (end < m_lines.size() && trim(m_lines[end].text).empty())
                {
                    ++end;
                }
            }
            else
            {
                while (end > range->first + 1 && trim(m_lines[end - 1].text).empty())
                {
                    --end;
                }
                if (end == m_lines.size() || end == range->second)
                {
                    // Last section, or no trailing blank lines: nothing separates the
                    // neighbours any more, so keep the blank lines in front of it.
                    begin = range->first;
                    if (end == m_lines.size())
                    {
                        // Last section: drop the now dangling separator in front of it.
                        while (begin > 0 && trim(m_lines[begin - 1].text).empty())
                        {
                            --begin;
                        }
                    }
                }
            }
            m_lines.erase(m_lines.begin() + static_cast<std::ptrdiff_t>(begin),
                          m_lines.begin() + static_cast<std::ptrdiff_t>(end));
        }
    }}
