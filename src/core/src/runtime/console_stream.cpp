#include <ac_srv/core/runtime/console_stream.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <ctime>

namespace ac_srv::core
{
    namespace
    {
        char lower(char c)
        {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }

        bool contains_nocase(std::string_view text, std::string_view needle)
        {
            if (needle.empty())
            {
                return true;
            }
            const auto it = std::ranges::search(text, needle, [](char a, char b) { return lower(a) == lower(b); });
            return !it.empty();
        }

        bool contains_any(std::string_view text, std::span<const std::string_view> words)
        {
            return std::ranges::any_of(words, [&](std::string_view word) { return contains_nocase(text, word); });
        }

        constexpr std::array<std::string_view, 10> kErrorWords{
            "error", "fatal", "panic", "exception", "failed", "failure", "cannot", "can't", "could not", "unable to",
        };
        constexpr std::array<std::string_view, 6> kWarningWords{
            "warning", "warn:", "invalid", "timed out", "timeout", "not found",
        };
    }

    ConsoleSeverity classify_console_line(ConsoleSource source, std::string_view text)
    {
        if (contains_any(text, kErrorWords))
        {
            return ConsoleSeverity::Error;
        }
        if (source == ConsoleSource::Stderr || contains_any(text, kWarningWords))
        {
            return ConsoleSeverity::Warning;
        }
        return ConsoleSeverity::Info;
    }

    bool ConsoleFilter::matches(const ConsoleLine& line) const
    {
        const bool shown = line.severity == ConsoleSeverity::Error     ? errors
                           : line.severity == ConsoleSeverity::Warning ? warnings
                                                                       : info;
        return shown && contains_nocase(line.text, search);
    }

    ConsoleStream::ConsoleStream(std::size_t capacity, Clock clock)
        : m_capacity{std::max<std::size_t>(capacity, 1)},
          m_clock{clock ? std::move(clock) : Clock{[] { return std::chrono::system_clock::now(); }}}
    {
    }

    void ConsoleStream::append(ConsoleSource source, std::string_view output)
    {
        std::scoped_lock lock{m_mutex};
        auto& partial = m_partial[static_cast<std::size_t>(source)];
        while (!output.empty())
        {
            const auto end = output.find('\n');
            if (end == std::string_view::npos)
            {
                partial.append(output);
                break;
            }
            partial.append(output.substr(0, end));
            output.remove_prefix(end + 1);
            if (!partial.empty() && partial.back() == '\r')
            {
                partial.pop_back();
            }
            push(source, partial);
            partial.clear();
        }
    }

    void ConsoleStream::append_line(ConsoleSource source, std::string_view line)
    {
        std::scoped_lock lock{m_mutex};
        push(source, line);
    }

    void ConsoleStream::flush()
    {
        std::scoped_lock lock{m_mutex};
        for (std::size_t i = 0; i < std::size(m_partial); ++i)
        {
            auto& partial = m_partial[i];
            if (!partial.empty())
            {
                if (partial.back() == '\r')
                {
                    partial.pop_back();
                }
                push(static_cast<ConsoleSource>(i), partial);
                partial.clear();
            }
        }
    }

    void ConsoleStream::push(ConsoleSource source, std::string_view text)
    {
        if (m_lines.size() == m_capacity)
        {
            m_lines.pop_front();
        }
        m_lines.push_back({++m_last, m_clock(), source, classify_console_line(source, text), std::string{text}});
    }

    std::vector<ConsoleLine> ConsoleStream::lines_after(std::uint64_t after) const
    {
        std::scoped_lock lock{m_mutex};
        const auto first = std::ranges::upper_bound(m_lines, after, {}, &ConsoleLine::sequence);
        return {first, m_lines.end()};
    }

    std::uint64_t ConsoleStream::last_sequence() const
    {
        std::scoped_lock lock{m_mutex};
        return m_last;
    }

    std::string format_console_line(const ConsoleLine& line)
    {
        const auto seconds = std::chrono::system_clock::to_time_t(line.time);
        std::tm local{};
        localtime_s(&local, &seconds);
        char stamp[16]{};
        std::strftime(stamp, sizeof stamp, "%H:%M:%S", &local);
        return std::string{stamp} + "  " + line.text;
    }

    std::string export_console_text(std::span<const ConsoleLine> lines)
    {
        std::string text;
        for (const auto& line : lines)
        {
            text += format_console_line(line);
            text += "\r\n";
        }
        return text;
    }
}
