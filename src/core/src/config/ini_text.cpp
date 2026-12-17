#include "ini_text.hpp"

#include <algorithm>
#include <charconv>

namespace ac_srv::core::detail
{
    namespace
    {
        constexpr std::string_view kBom = "\xEF\xBB\xBF";

        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t");
            if (first == std::string_view::npos)
            {
                return {};
            }
            const auto last = text.find_last_not_of(" \t");
            return text.substr(first, last - first + 1);
        }

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
                return lower(x) == lower(y);
            });
        }

        // "[NAME]" -> "NAME"; nullopt when the line is not a section header.
        std::optional<std::string_view> header_name(std::string_view line)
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

        bool is_comment_or_blank(std::string_view line)
        {
            const auto text = trim(line);
            return text.empty() || text.front() == ';' || text.front() == '#';
        }

        // Key of a "KEY=value" line; nullopt for headers, comments and blank lines.
        std::optional<std::string_view> key_of(std::string_view line)
        {
            if (is_comment_or_blank(line) || header_name(line))
            {
                return std::nullopt;
            }
            const auto eq = line.find('=');
            if (eq == std::string_view::npos)
            {
                return std::nullopt;
            }
            return trim(line.substr(0, eq));
        }

        std::string_view value_of(std::string_view line)
        {
            const auto eq = line.find('=');
            return trim(line.substr(eq + 1));
        }

        std::string sanitize(std::string_view value)
        {
            std::string result{value};
            std::ranges::replace(result, '\r', ' ');
            std::ranges::replace(result, '\n', ' ');
            return result;
        }
    }

    IniText::IniText(std::string_view text)
    {
        if (text.starts_with(kBom))
        {
            m_bom = kBom;
            text.remove_prefix(kBom.size());
        }
        while (!text.empty())
        {
            const auto end = text.find('\n');
            if (end == std::string_view::npos)
            {
                m_lines.push_back({std::string{text}, {}});
                break;
            }
            auto line = text.substr(0, end);
            std::string eol = "\n";
            if (line.ends_with('\r'))
            {
                line.remove_suffix(1);
                eol = "\r\n";
            }
            m_lines.push_back({std::string{line}, std::move(eol)});
            text.remove_prefix(end + 1);
        }
    }

    std::string IniText::str() const
    {
        std::string result = m_bom;
        for (const auto& line : m_lines)
        {
            result += line.text;
            result += line.eol;
        }
        return result;
    }

    std::string_view IniText::default_eol() const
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

    std::optional<std::pair<std::size_t, std::size_t>> IniText::find_section(std::string_view section) const
    {
        std::optional<std::size_t> header;
        bool in_section = section.empty();
        for (std::size_t i = 0; i < m_lines.size(); ++i)
        {
            const auto name = header_name(m_lines[i].text);
            if (!name)
            {
                continue;
            }
            if (in_section)
            {
                return std::pair{header ? *header : std::string_view::npos, i};
            }
            if (iequals(*name, section))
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

    bool IniText::has_section(std::string_view section) const
    {
        return find_section(section).has_value();
    }

    std::vector<std::string> IniText::section_names() const
    {
        std::vector<std::string> names;
        for (const auto& line : m_lines)
        {
            if (const auto name = header_name(line.text))
            {
                names.emplace_back(*name);
            }
        }
        return names;
    }

    std::optional<std::string> IniText::get(std::string_view section, std::string_view key) const
    {
        const auto range = find_section(section);
        if (!range)
        {
            return std::nullopt;
        }
        const auto first = range->first == std::string_view::npos ? 0 : range->first + 1;
        for (auto i = first; i < range->second; ++i)
        {
            const auto k = key_of(m_lines[i].text);
            if (k && iequals(*k, key))
            {
                return std::string{value_of(m_lines[i].text)};
            }
        }
        return std::nullopt;
    }

    std::vector<std::pair<std::string, std::string>> IniText::entries(std::string_view section) const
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
            if (!k || std::ranges::any_of(result, [&](const auto& entry) { return iequals(entry.first, *k); }))
            {
                continue;
            }
            result.emplace_back(std::string{*k}, std::string{value_of(m_lines[i].text)});
        }
        return result;
    }

    void IniText::set(std::string_view section, std::string_view key, std::string_view value)
    {
        const auto line_text = std::string{key} + "=" + sanitize(value);
        const auto eol = std::string{default_eol()};
        const auto range = find_section(section);
        if (!range)
        {
            if (!m_lines.empty())
            {
                if (m_lines.back().eol.empty())
                {
                    m_lines.back().eol = eol;
                }
                if (!trim(m_lines.back().text).empty())
                {
                    m_lines.push_back({{}, eol});
                }
            }
            m_lines.push_back({"[" + std::string{section} + "]", eol});
            m_lines.push_back({line_text, eol});
            return;
        }

        const auto first = range->first == std::string_view::npos ? 0 : range->first + 1;
        auto insert_at = first;
        for (auto i = first; i < range->second; ++i)
        {
            const auto k = key_of(m_lines[i].text);
            if (k && iequals(*k, key))
            {
                const auto eq = m_lines[i].text.find('=');
                // Keep the original key spelling and any spacing before the '='.
                m_lines[i].text = m_lines[i].text.substr(0, eq + 1) + sanitize(value);
                return;
            }
            if (!trim(m_lines[i].text).empty())
            {
                insert_at = i + 1;
            }
        }
        if (insert_at > 0 && m_lines[insert_at - 1].eol.empty())
        {
            m_lines[insert_at - 1].eol = eol;
        }
        m_lines.insert(m_lines.begin() + static_cast<std::ptrdiff_t>(insert_at),
                       Line{line_text, eol});
    }

    void IniText::set_unless_default(std::string_view section, std::string_view key, std::string_view value,
                                     std::string_view absent_default)
    {
        if (get(section, key) || value != absent_default)
        {
            set(section, key, value);
        }
    }

    void IniText::erase(std::string_view section, std::string_view key)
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
            if (k && iequals(*k, key))
            {
                m_lines.erase(m_lines.begin() + static_cast<std::ptrdiff_t>(i - 1));
            }
        }
    }

    void IniText::remove_section(std::string_view section)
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
    }

    int get_int(const IniText& ini, std::string_view section, std::string_view key, int fallback)
    {
        const auto value = ini.get(section, key);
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
}
