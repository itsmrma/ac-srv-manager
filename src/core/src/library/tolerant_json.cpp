#include <ac_srv/core/library/tolerant_json.hpp>

#include <array>
#include <cstdint>

namespace ac_srv::core::library
{
    namespace
    {
        void append_utf8(std::string& out, char32_t cp)
        {
            if (cp < 0x80)
            {
                out += static_cast<char>(cp);
            }
            else if (cp < 0x800)
            {
                out += static_cast<char>(0xC0 | (cp >> 6));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
            else if (cp < 0x10000)
            {
                out += static_cast<char>(0xE0 | (cp >> 12));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
            else
            {
                out += static_cast<char>(0xF0 | (cp >> 18));
                out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
        }

        bool is_valid_utf8(std::string_view s)
        {
            std::size_t i = 0;
            while (i < s.size())
            {
                const auto c = static_cast<std::uint8_t>(s[i]);
                if (c < 0x80)
                {
                    ++i;
                    continue;
                }
                std::size_t extra = 0;
                char32_t min = 0;
                if ((c & 0xE0) == 0xC0) { extra = 1; min = 0x80; }
                else if ((c & 0xF0) == 0xE0) { extra = 2; min = 0x800; }
                else if ((c & 0xF8) == 0xF0) { extra = 3; min = 0x10000; }
                else { return false; }
                if (i + extra >= s.size()) return false;

                char32_t cp = c & (0x3Fu >> extra);
                for (std::size_t k = 1; k <= extra; ++k)
                {
                    const auto cc = static_cast<std::uint8_t>(s[i + k]);
                    if ((cc & 0xC0) != 0x80) return false;
                    cp = (cp << 6) | (cc & 0x3Fu);
                }
                if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
                i += extra + 1;
            }
            return true;
        }

        // Windows-1252 code points for bytes 0x80-0x9F (0 = undefined in the code page).
        constexpr std::array<char32_t, 32> kCp1252High{
            0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
            0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
            0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
            0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178,
        };

        std::string decode_windows_1252(std::string_view s)
        {
            std::string out;
            out.reserve(s.size() + s.size() / 8);
            for (const char ch : s)
            {
                const auto b = static_cast<std::uint8_t>(ch);
                if (b < 0x80)
                {
                    out += ch;
                }
                else if (b < 0xA0)
                {
                    const auto cp = kCp1252High[b - 0x80];
                    append_utf8(out, cp != 0 ? cp : char32_t{0xFFFD});
                }
                else
                {
                    append_utf8(out, b);
                }
            }
            return out;
        }

        std::string decode_utf16(std::string_view s, bool little_endian)
        {
            auto unit = [&](std::size_t i) -> char32_t {
                const char32_t a = static_cast<std::uint8_t>(s[i]);
                const char32_t b = static_cast<std::uint8_t>(s[i + 1]);
                return little_endian ? (a | (b << 8)) : ((a << 8) | b);
            };

            std::string out;
            out.reserve(s.size() / 2);
            for (std::size_t i = 0; i + 1 < s.size(); i += 2)
            {
                char32_t cp = unit(i);
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 3 < s.size())
                {
                    const char32_t low = unit(i + 2);
                    if (low >= 0xDC00 && low <= 0xDFFF)
                    {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        i += 2;
                    }
                }
                if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
                append_utf8(out, cp);
            }
            return out;
        }

        // Converts the raw file bytes into UTF-8 text without a byte order mark.
        std::string decode_text(std::string_view raw, std::vector<std::string>& diagnostics)
        {
            if (raw.starts_with("\xEF\xBB\xBF"))
            {
                raw.remove_prefix(3);
            }
            else if (raw.starts_with("\xFF\xFE"))
            {
                diagnostics.emplace_back("decoded UTF-16LE text");
                return decode_utf16(raw.substr(2), true);
            }
            else if (raw.starts_with("\xFE\xFF"))
            {
                diagnostics.emplace_back("decoded UTF-16BE text");
                return decode_utf16(raw.substr(2), false);
            }

            if (is_valid_utf8(raw)) return std::string{raw};

            diagnostics.emplace_back("text is not valid UTF-8; decoded as Windows-1252");
            return decode_windows_1252(raw);
        }

        constexpr bool is_space(char c) noexcept
        {
            return c == ' ' || c == '\t' || c == '\r' || c == '\n';
        }

        constexpr bool is_hex(char c) noexcept
        {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        }

        // Single pass over decoded text that copies it to strict JSON.
        class Sanitizer
        {
        public:
            explicit Sanitizer(std::string_view text) : m_in{text}
            {
                m_out.reserve(text.size() + 16);
            }

            std::string run()
            {
                while (m_pos < m_in.size())
                {
                    const char c = m_in[m_pos];
                    if (c == '"')
                    {
                        copy_string();
                    }
                    else if (const auto end = skip_comment_at(m_pos); end != m_pos)
                    {
                        m_pos = end;
                        m_comments = true;
                    }
                    else if (c == ',' && is_trailing_comma())
                    {
                        ++m_pos;
                        m_trailing_commas = true;
                    }
                    else if (!is_space(c) && !is_structural(c))
                    {
                        copy_bare_value();
                    }
                    else
                    {
                        m_out += c;
                        ++m_pos;
                    }
                }
                return std::move(m_out);
            }

            void report(std::vector<std::string>& diagnostics) const
            {
                if (m_control_chars) diagnostics.emplace_back("escaped raw control characters inside strings");
                if (m_stray_backslashes) diagnostics.emplace_back("escaped invalid backslash sequences inside strings");
                if (m_inner_quotes) diagnostics.emplace_back("escaped unescaped quotes inside strings");
                if (m_comments) diagnostics.emplace_back("removed comments");
                if (m_trailing_commas) diagnostics.emplace_back("removed trailing commas");
                if (m_unterminated) diagnostics.emplace_back("closed an unterminated string");
                if (m_bare_values) diagnostics.emplace_back("quoted bare values that are not valid JSON");
            }

        private:
            static constexpr bool is_structural(char c) noexcept
            {
                return c == '{' || c == '}' || c == '[' || c == ']' || c == ',' || c == ':' || c == '"';
            }

            // -?(0|[1-9][0-9]*)(.[0-9]+)?([eE][+-]?[0-9]+)?
            static bool is_json_number(std::string_view t) noexcept
            {
                std::size_t i = 0;
                auto digits = [&] {
                    const auto start = i;
                    while (i < t.size() && t[i] >= '0' && t[i] <= '9') ++i;
                    return i - start;
                };
                if (i < t.size() && t[i] == '-') ++i;
                if (i < t.size() && t[i] == '0') ++i;
                else if (digits() == 0) return false;
                if (i < t.size() && t[i] == '.')
                {
                    ++i;
                    if (digits() == 0) return false;
                }
                if (i < t.size() && (t[i] == 'e' || t[i] == 'E'))
                {
                    ++i;
                    if (i < t.size() && (t[i] == '+' || t[i] == '-')) ++i;
                    if (digits() == 0) return false;
                }
                return i == t.size();
            }

            // Copies a value written without quotes: JSON literals and numbers stay as they
            // are, anything else (02, clockwise, unquoted keys) becomes a string.
            void copy_bare_value()
            {
                const auto start = m_pos;
                while (m_pos < m_in.size() && !is_space(m_in[m_pos]) && !is_structural(m_in[m_pos]) &&
                       skip_comment_at(m_pos) == m_pos)
                {
                    ++m_pos;
                }
                const auto token = m_in.substr(start, m_pos - start);
                if (token == "true" || token == "false" || token == "null" || is_json_number(token))
                {
                    m_out += token;
                    return;
                }
                m_bare_values = true;
                m_out += '"';
                for (const char c : token)
                {
                    if (c == '\\') m_out += '\\';
                    if (static_cast<unsigned char>(c) < 0x20) escape_control(c);
                    else m_out += c;
                }
                m_out += '"';
            }

            // Position after a // or /* */ comment starting at pos, or pos itself when there is none.
            std::size_t skip_comment_at(std::size_t pos) const
            {
                if (pos + 1 >= m_in.size() || m_in[pos] != '/') return pos;
                if (m_in[pos + 1] == '/')
                {
                    const auto nl = m_in.find('\n', pos);
                    return nl == std::string_view::npos ? m_in.size() : nl;
                }
                if (m_in[pos + 1] == '*')
                {
                    const auto close = m_in.find("*/", pos + 2);
                    return close == std::string_view::npos ? m_in.size() : close + 2;
                }
                return pos;
            }

            // Next position after pos that is neither whitespace nor a comment.
            std::size_t next_significant(std::size_t pos, bool& crossed_newline) const
            {
                while (pos < m_in.size())
                {
                    if (is_space(m_in[pos]))
                    {
                        crossed_newline = crossed_newline || m_in[pos] == '\n';
                        ++pos;
                        continue;
                    }
                    const auto after = skip_comment_at(pos);
                    if (after == pos) break;
                    pos = after;
                }
                return pos;
            }

            bool is_trailing_comma() const
            {
                bool newline = false;
                const auto next = next_significant(m_pos + 1, newline);
                return next >= m_in.size() || m_in[next] == '}' || m_in[next] == ']';
            }

            // A quote closes the string when a JSON delimiter, the end of the text or a line
            // break follows it; otherwise it is an unescaped quote that belongs to the text.
            bool closes_string(std::size_t quote_pos) const
            {
                bool newline = false;
                const auto next = next_significant(quote_pos + 1, newline);
                if (next >= m_in.size() || newline) return true;
                const char c = m_in[next];
                return c == ',' || c == ':' || c == '}' || c == ']';
            }

            void copy_string()
            {
                m_out += '"';
                ++m_pos;
                while (m_pos < m_in.size())
                {
                    const char c = m_in[m_pos];
                    if (c == '"')
                    {
                        ++m_pos;
                        if (closes_string(m_pos - 1))
                        {
                            m_out += '"';
                            return;
                        }
                        m_out += "\\\"";
                        m_inner_quotes = true;
                    }
                    else if (c == '\\')
                    {
                        copy_escape();
                    }
                    else if (static_cast<unsigned char>(c) < 0x20)
                    {
                        escape_control(c);
                        ++m_pos;
                    }
                    else
                    {
                        m_out += c;
                        ++m_pos;
                    }
                }
                m_out += '"';
                m_unterminated = true;
            }

            void copy_escape()
            {
                if (m_pos + 1 < m_in.size())
                {
                    const char next = m_in[m_pos + 1];
                    bool valid = next == '"' || next == '\\' || next == '/' || next == 'b' || next == 'f' ||
                                 next == 'n' || next == 'r' || next == 't';
                    if (next == 'u')
                    {
                        valid = m_pos + 5 < m_in.size() && is_hex(m_in[m_pos + 2]) && is_hex(m_in[m_pos + 3]) &&
                                is_hex(m_in[m_pos + 4]) && is_hex(m_in[m_pos + 5]);
                    }
                    if (valid)
                    {
                        m_out += '\\';
                        m_out += next;
                        m_pos += 2;
                        return;
                    }
                }
                // Not a JSON escape (e.g. a Windows path separator): keep the backslash as text.
                m_out += "\\\\";
                m_stray_backslashes = true;
                ++m_pos;
            }

            void escape_control(char c)
            {
                m_control_chars = true;
                switch (c)
                {
                case '\n': m_out += "\\n"; return;
                case '\r': m_out += "\\r"; return;
                case '\t': m_out += "\\t"; return;
                case '\b': m_out += "\\b"; return;
                case '\f': m_out += "\\f"; return;
                default: break;
                }
                constexpr char hex[] = "0123456789abcdef";
                const auto u = static_cast<unsigned char>(c);
                m_out += "\\u00";
                m_out += hex[u >> 4];
                m_out += hex[u & 0xF];
            }

            std::string_view m_in;
            std::string m_out;
            std::size_t m_pos = 0;
            bool m_control_chars = false;
            bool m_stray_backslashes = false;
            bool m_inner_quotes = false;
            bool m_comments = false;
            bool m_trailing_commas = false;
            bool m_unterminated = false;
            bool m_bare_values = false;
        };
    }

    SanitizedJson sanitize_ac_json(std::string_view raw)
    {
        SanitizedJson result;
        const auto text = decode_text(raw, result.diagnostics);
        Sanitizer sanitizer{text};
        result.text = sanitizer.run();
        sanitizer.report(result.diagnostics);
        return result;
    }
}
