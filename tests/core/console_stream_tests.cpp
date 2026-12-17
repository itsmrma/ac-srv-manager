// Console Stream: buffering, severity, filtering and export of Server Instance log lines.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/runtime/console_stream.hpp>

#include <regex>
#include <string>
#include <thread>
#include <vector>

using ac_srv::core::ConsoleFilter;
using ac_srv::core::ConsoleLine;
using ac_srv::core::ConsoleSeverity;
using ac_srv::core::ConsoleSource;
using ac_srv::core::ConsoleStream;

namespace
{
    std::vector<std::string> texts(const std::vector<ConsoleLine>& lines)
    {
        std::vector<std::string> result;
        for (const auto& line : lines)
        {
            result.push_back(line.text);
        }
        return result;
    }

    ConsoleLine line(std::string text, ConsoleSeverity severity, ConsoleSource source = ConsoleSource::Stdout)
    {
        return {1, {}, source, severity, std::move(text)};
    }
}

TEST_CASE("Output chunks become numbered lines, whatever the pipe's chunk boundaries", "[console]")
{
    ConsoleStream stream;
    stream.append(ConsoleSource::Stdout, "Assetto Corsa Dedicated Server 1.16\r\nProtocol ver");
    stream.append(ConsoleSource::Stderr, "panic: boom\n");
    stream.append(ConsoleSource::Stdout, "sion: 202\r\n\r\nServer started\n");
    stream.append(ConsoleSource::Stdout, "Lobby registration");

    const auto lines = stream.lines_after();
    CHECK(texts(lines) == std::vector<std::string>{"Assetto Corsa Dedicated Server 1.16", "panic: boom", "Protocol version: 202", "",
                                                   "Server started"});
    CHECK(lines[1].source == ConsoleSource::Stderr);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        CHECK(lines[i].sequence == i + 1);
    }
    CHECK(stream.last_sequence() == 5);

    // The unfinished line arrives once the process ends.
    stream.flush();
    CHECK(texts(stream.lines_after(5)) == std::vector<std::string>{"Lobby registration"});
    stream.flush();
    CHECK(stream.last_sequence() == 6);
}

TEST_CASE("The Console Stream keeps only the newest lines once its ring buffer is full", "[console]")
{
    CHECK(ConsoleStream{}.capacity() == 20'000);

    ConsoleStream stream{3};
    for (int i = 1; i <= 5; ++i)
    {
        stream.append_line(ConsoleSource::Stdout, "line " + std::to_string(i));
    }
    const auto lines = stream.lines_after();
    CHECK(texts(lines) == std::vector<std::string>{"line 3", "line 4", "line 5"});
    CHECK(lines.front().sequence == 3);

    // A reader that last saw line 1 continues with what is still buffered.
    CHECK(texts(stream.lines_after(1)) == std::vector<std::string>{"line 3", "line 4", "line 5"});
    CHECK(texts(stream.lines_after(4)) == std::vector<std::string>{"line 5"});
    CHECK(stream.lines_after(5).empty());
}

TEST_CASE("Lines appended from several reader threads are all kept in one sequence", "[console]")
{
    ConsoleStream stream;
    std::vector<std::thread> writers;
    for (int t = 0; t < 4; ++t)
    {
        writers.emplace_back([&stream, t] {
            for (int i = 0; i < 250; ++i)
            {
                stream.append(t % 2 ? ConsoleSource::Stderr : ConsoleSource::Stdout, "x\n");
            }
        });
    }
    for (auto& writer : writers)
    {
        writer.join();
    }
    const auto lines = stream.lines_after();
    REQUIRE(lines.size() == 1000);
    CHECK(lines.back().sequence == 1000);
}

TEST_CASE("Console lines are stamped by the stream's clock and classified by severity", "[console]")
{
    const auto noon = std::chrono::system_clock::time_point{std::chrono::hours{24 * 20000 + 12}};
    ConsoleStream stream{100, [noon] { return noon; }};
    stream.append(ConsoleSource::Stdout, "Server started\n");
    stream.append(ConsoleSource::Stdout, "ERROR: cannot find content/tracks/magione/data/surfaces.ini\n");
    stream.append(ConsoleSource::Stdout, "Warning: lobby registration retry in 30s\n");
    stream.append(ConsoleSource::Stderr, "some text on stderr\n");

    const auto lines = stream.lines_after();
    REQUIRE(lines.size() == 4);
    CHECK(lines[0].time == noon);
    CHECK(lines[0].severity == ConsoleSeverity::Info);
    CHECK(lines[1].severity == ConsoleSeverity::Error);
    CHECK(lines[2].severity == ConsoleSeverity::Warning);
    CHECK(lines[3].severity == ConsoleSeverity::Warning); // stderr output is never plain information
}

TEST_CASE("acServer's wording decides a line's severity", "[console]")
{
    using ac_srv::core::classify_console_line;
    const auto out = ConsoleSource::Stdout;
    CHECK(classify_console_line(out, "TCP listener started on port 9600") == ConsoleSeverity::Info);
    CHECK(classify_console_line(out, "Error loading checksum for content/cars/abarth500/data.acd") == ConsoleSeverity::Error);
    CHECK(classify_console_line(out, "FATAL: failed to bind UDP port 9600") == ConsoleSeverity::Error);
    CHECK(classify_console_line(out, "Could not open cfg/entry_list.ini") == ConsoleSeverity::Error);
    CHECK(classify_console_line(out, "panic: runtime error: index out of range") == ConsoleSeverity::Error);
    CHECK(classify_console_line(out, "WARNING: no weather configured") == ConsoleSeverity::Warning);
    CHECK(classify_console_line(out, "Invalid GUID in blacklist.txt") == ConsoleSeverity::Warning);
    CHECK(classify_console_line(out, "Lobby request timed out") == ConsoleSeverity::Warning);
    CHECK(classify_console_line(ConsoleSource::Stderr, "panic: boom") == ConsoleSeverity::Error);
    CHECK(classify_console_line(ConsoleSource::Manager, "Server Instance started") == ConsoleSeverity::Info);
}

TEST_CASE("The Console Stream filter combines severity toggles with a case-insensitive search", "[console]")
{
    ConsoleFilter all;
    CHECK(all.matches(line("Server started", ConsoleSeverity::Info)));

    ConsoleFilter search{.search = "LOBBY"};
    CHECK(search.matches(line("Lobby registration successful", ConsoleSeverity::Info)));
    CHECK_FALSE(search.matches(line("Server started", ConsoleSeverity::Info)));

    ConsoleFilter problems{.info = false};
    CHECK_FALSE(problems.matches(line("Server started", ConsoleSeverity::Info)));
    CHECK(problems.matches(line("Invalid GUID", ConsoleSeverity::Warning)));
    CHECK(problems.matches(line("Error loading", ConsoleSeverity::Error)));

    ConsoleFilter errors_with_text{.search = "udp", .info = false, .warnings = false};
    CHECK(errors_with_text.matches(line("failed to bind UDP port", ConsoleSeverity::Error)));
    CHECK_FALSE(errors_with_text.matches(line("failed to bind TCP port", ConsoleSeverity::Error)));
    CHECK_FALSE(errors_with_text.matches(line("UDP plugin timed out", ConsoleSeverity::Warning)));
}

TEST_CASE("Exported Console Stream text has one time-stamped line per log line", "[console]")
{
    ConsoleStream stream;
    stream.append(ConsoleSource::Stdout, "Server started\nLobby registration successful\n");
    const auto lines = stream.lines_after();

    const auto text = ac_srv::core::export_console_text(lines);
    const std::regex expected{"\\d\\d:\\d\\d:\\d\\d  Server started\r\n\\d\\d:\\d\\d:\\d\\d  Lobby registration successful\r\n"};
    CHECK(std::regex_match(text, expected));
    CHECK(ac_srv::core::format_console_line(lines[0]) + "\r\n" == text.substr(0, text.find('\n') + 1));
    CHECK(ac_srv::core::export_console_text({}).empty());
}
