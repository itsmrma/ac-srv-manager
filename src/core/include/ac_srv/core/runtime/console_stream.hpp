#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // Console Stream: the live, filterable stdout/stderr log lines of a Server Instance, kept in a
    // bounded ring buffer that outlives the process (so a crashed server's last words stay readable).

    enum class ConsoleSource
    {
        Stdout,
        Stderr,
        Manager, // notes from ac-srv-manager itself (started, stopped, exit code)
    };

    enum class ConsoleSeverity
    {
        Info,
        Warning,
        Error,
    };

    struct ConsoleLine
    {
        std::uint64_t sequence = 0; // 1 for the first line ever appended, increasing by one
        std::chrono::system_clock::time_point time;
        ConsoleSource source = ConsoleSource::Stdout;
        ConsoleSeverity severity = ConsoleSeverity::Info;
        std::string text; // one line without its line break

        friend bool operator==(const ConsoleLine&, const ConsoleLine&) = default;
    };

    // Severity of a log line from its wording (acServer prints no level prefixes).
    [[nodiscard]] ConsoleSeverity classify_console_line(ConsoleSource source, std::string_view text);

    // What the Console Stream page shows: lines of the enabled severities containing the search
    // text (case-insensitive; empty matches everything).
    struct ConsoleFilter
    {
        std::string search;
        bool info = true;
        bool warnings = true;
        bool errors = true;

        [[nodiscard]] bool matches(const ConsoleLine& line) const;
    };

    // Thread-safe: process reader threads append while the UI reads.
    class ConsoleStream
    {
    public:
        using Clock = std::function<std::chrono::system_clock::time_point()>;
        static constexpr std::size_t kDefaultCapacity = 20'000;

        explicit ConsoleStream(std::size_t capacity = kDefaultCapacity, Clock clock = {});

        // Appends raw output. Lines end at '\n' ("\r\n" too); an unfinished line waits for the
        // rest of its text, or for flush().
        void append(ConsoleSource source, std::string_view output);
        // Appends one complete line.
        void append_line(ConsoleSource source, std::string_view line);
        // Completes the unfinished lines of every source (the process ended).
        void flush();

        // Buffered lines with a sequence greater than `after`, oldest first. The oldest lines are
        // dropped once the buffer holds `capacity` lines.
        [[nodiscard]] std::vector<ConsoleLine> lines_after(std::uint64_t after = 0) const;
        [[nodiscard]] std::uint64_t last_sequence() const;
        [[nodiscard]] std::size_t capacity() const noexcept { return m_capacity; }

    private:
        void push(ConsoleSource source, std::string_view text);

        const std::size_t m_capacity;
        Clock m_clock;
        mutable std::mutex m_mutex;
        std::deque<ConsoleLine> m_lines;
        std::uint64_t m_last = 0;
        std::string m_partial[3];
    };

    // "HH:MM:SS  text" in local time, the form used for copy and save.
    [[nodiscard]] std::string format_console_line(const ConsoleLine& line);

    // The lines as a text file (UTF-8, CRLF line breaks, one formatted line each).
    [[nodiscard]] std::string export_console_text(std::span<const ConsoleLine> lines);
}
