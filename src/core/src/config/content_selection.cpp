#include <ac_srv/core/config/content_selection.hpp>

#include <ac_srv/core/library/content_queries.hpp>

#include <algorithm>
#include <cctype>
#include <optional>
#include <utility>

namespace ac_srv::core
{
    namespace
    {
        constexpr std::string_view kSection = "SERVER";

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
            });
        }

        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t");
            if (first == std::string_view::npos) return {};
            const auto last = text.find_last_not_of(" \t");
            return text.substr(first, last - first + 1);
        }

        std::vector<std::string> split_list(std::string_view value)
        {
            std::vector<std::string> items;
            while (true)
            {
                const auto end = value.find(';');
                const auto item = trim(value.substr(0, end));
                if (!item.empty()) items.emplace_back(item);
                if (end == std::string_view::npos) break;
                value.remove_prefix(end + 1);
            }
            return items;
        }

        std::string join_list(const std::vector<std::string>& items)
        {
            std::string joined;
            for (const auto& item : items)
            {
                if (!joined.empty()) joined += ';';
                joined += item;
            }
            return joined;
        }

        // CSP encodes a minimum CSP version in TRACK as "csp/<version>/../<track>".
        std::string_view csp_prefix(std::string_view track_value)
        {
            if (!track_value.starts_with("csp/")) return {};
            const auto marker = track_value.rfind("/../");
            return marker == std::string_view::npos ? std::string_view{} : track_value.substr(0, marker + 4);
        }

        // ---- line-level view of the [SERVER] section -------------------------------------

        struct Line
        {
            std::string text; // without its line break
            std::string eol;  // "\n", "\r\n" or "" for a final line without one
        };

        std::vector<Line> split_lines(std::string_view text)
        {
            std::vector<Line> lines;
            while (!text.empty())
            {
                const auto end = text.find('\n');
                if (end == std::string_view::npos)
                {
                    lines.push_back({std::string{text}, ""});
                    break;
                }
                const bool crlf = end > 0 && text[end - 1] == '\r';
                lines.push_back({std::string{text.substr(0, crlf ? end - 1 : end)}, crlf ? "\r\n" : "\n"});
                text.remove_prefix(end + 1);
            }
            return lines;
        }

        std::optional<std::string_view> section_name(std::string_view line)
        {
            line = trim(line);
            if (!line.starts_with('[')) return std::nullopt;
            const auto close = line.find(']');
            if (close == std::string_view::npos) return std::nullopt;
            return trim(line.substr(1, close - 1));
        }

        // Key and value of a KEY=value line; nothing for comments, blanks and section headers.
        std::optional<std::pair<std::string_view, std::string_view>> key_value(std::string_view line)
        {
            const auto trimmed = trim(line);
            if (trimmed.empty() || trimmed.front() == ';' || trimmed.front() == '#' || trimmed.front() == '[') return std::nullopt;
            const auto equals = trimmed.find('=');
            if (equals == std::string_view::npos) return std::nullopt;
            return std::pair{trim(trimmed.substr(0, equals)), trim(trimmed.substr(equals + 1))};
        }

        class ServerSection
        {
        public:
            explicit ServerSection(std::string_view text) : m_lines{split_lines(text)}
            {
                for (const auto& line : m_lines)
                {
                    if (!line.eol.empty())
                    {
                        m_eol = line.eol;
                        break;
                    }
                }
                for (std::size_t i = 0; i < m_lines.size(); ++i)
                {
                    const auto name = section_name(m_lines[i].text);
                    if (!name) continue;
                    if (m_header) break;
                    if (iequals(*name, kSection))
                    {
                        m_header = i;
                        m_end = m_lines.size();
                        for (std::size_t j = i + 1; j < m_lines.size(); ++j)
                        {
                            if (section_name(m_lines[j].text))
                            {
                                m_end = j;
                                break;
                            }
                        }
                    }
                }
            }

            [[nodiscard]] std::optional<std::string_view> get(std::string_view key) const
            {
                if (const auto index = find(key)) return key_value(m_lines[*index].text)->second;
                return std::nullopt;
            }

            void set(std::string_view key, std::string_view value)
            {
                auto text = std::string{key} + "=" + std::string{value};
                if (const auto index = find(key))
                {
                    m_lines[*index].text = std::move(text);
                    return;
                }
                if (!m_header)
                {
                    m_lines.insert(m_lines.begin(), {"[" + std::string{kSection} + "]", m_eol});
                    m_header = 0;
                    m_end = 1;
                    // Keep a blank line between the new section and existing content.
                    if (m_lines.size() > 1) m_lines.insert(m_lines.begin() + 1, {"", m_eol});
                }
                // After the last non-blank line of the section.
                auto at = m_end;
                while (at > *m_header + 1 && trim(m_lines[at - 1].text).empty()) --at;
                if (at > 0 && m_lines[at - 1].eol.empty()) m_lines[at - 1].eol = m_eol;
                m_lines.insert(m_lines.begin() + static_cast<std::ptrdiff_t>(at), {std::move(text), m_eol});
                ++m_end;
            }

            [[nodiscard]] std::string render() const
            {
                std::string out;
                for (const auto& line : m_lines) out += line.text + line.eol;
                return out;
            }

        private:
            [[nodiscard]] std::optional<std::size_t> find(std::string_view key) const
            {
                if (!m_header) return std::nullopt;
                for (auto i = *m_header + 1; i < m_end; ++i)
                {
                    if (const auto kv = key_value(m_lines[i].text); kv && iequals(kv->first, key)) return i;
                }
                return std::nullopt;
            }

            std::vector<Line> m_lines;
            std::string m_eol = "\n";
            std::optional<std::size_t> m_header;
            std::size_t m_end = 0;
        };
    }

    ContentSelection read_content_selection(std::string_view server_cfg)
    {
        const ServerSection section{server_cfg};
        ContentSelection selection;
        const auto track = section.get("TRACK").value_or("");
        selection.track = std::string{track.substr(csp_prefix(track).size())};
        selection.config_track = std::string{section.get("CONFIG_TRACK").value_or("")};
        selection.cars = split_list(section.get("CARS").value_or(""));
        selection.legal_tyres = split_list(section.get("LEGAL_TYRES").value_or(""));
        return selection;
    }

    std::string write_content_selection(std::string_view server_cfg, const ContentSelection& selection)
    {
        ServerSection section{server_cfg};
        const auto current = read_content_selection(server_cfg);

        const auto track = section.get("TRACK");
        if (!track || current.track != selection.track)
        {
            section.set("TRACK", std::string{csp_prefix(track.value_or(""))} + selection.track);
        }
        if (!section.get("CONFIG_TRACK") || current.config_track != selection.config_track)
        {
            section.set("CONFIG_TRACK", selection.config_track);
        }
        if (!section.get("CARS") || current.cars != selection.cars) section.set("CARS", join_list(selection.cars));
        if (!section.get("LEGAL_TYRES") || current.legal_tyres != selection.legal_tyres)
        {
            section.set("LEGAL_TYRES", join_list(selection.legal_tyres));
        }
        return section.render();
    }

    MissingContent find_missing_content(const ContentSelection& selection, std::span<const library::Car> cars,
                                        std::span<const library::Track> tracks)
    {
        MissingContent missing;
        if (!selection.track.empty())
        {
            const auto track = std::ranges::find_if(tracks, [&](const auto& t) { return iequals(t.id, selection.track); });
            if (track == tracks.end()) missing.track = true;
            else missing.layout = library::find_layout(*track, selection.config_track) == nullptr;
        }

        std::vector<library::Car> installed;
        for (const auto& id : selection.cars)
        {
            const auto car = std::ranges::find_if(cars, [&](const auto& c) { return iequals(c.id, id); });
            if (car == cars.end()) missing.cars.push_back(id);
            else installed.push_back(*car);
        }

        const auto offered = library::legal_tyre_options(installed);
        for (const auto& tyre : selection.legal_tyres)
        {
            if (std::ranges::none_of(offered, [&](const auto& o) { return o.short_name == tyre; })) missing.legal_tyres.push_back(tyre);
        }
        return missing;
    }
}
