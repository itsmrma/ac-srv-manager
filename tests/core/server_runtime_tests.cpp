// Server Runtime: concurrent Server Instances in isolated Runtime Stages, driven through the
// injected Process adapter (a fake child process) and real temporary directories. The production
// Win32 launcher is exercised against the Windows command interpreter.
#include <catch_amalgamated.hpp>

#include "library_fixtures.hpp"

#include <ac_srv/core/runtime/server_runtime.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace library_fixtures;
using ac_srv::core::ConsoleLine;
using ac_srv::core::ConsoleSeverity;
using ac_srv::core::ConsoleSource;
using ac_srv::core::InstanceLaunch;
using ac_srv::core::InstanceStatus;
using ac_srv::core::PresetConfig;
using ac_srv::core::ProcessEvents;
using ac_srv::core::ProcessSpec;
using ac_srv::core::ServerRuntime;

namespace
{
    // ---- Fake child process ----------------------------------------------------------------

    struct FakeProcess
    {
        ProcessSpec spec;
        ProcessEvents events;
        std::atomic<bool> terminated{false};
        std::atomic<bool> exited{false};
        bool async_exit = false; // terminate() lets the exit arrive later from another thread
        std::thread exit_thread;

        void print(ConsoleSource source, std::string_view text) { events.output(source, text); }

        void exit(int code)
        {
            if (!exited.exchange(true))
            {
                events.exited(code);
            }
        }
    };

    class FakeChild : public ac_srv::core::ChildProcess
    {
    public:
        explicit FakeChild(std::shared_ptr<FakeProcess> process) : m_process{std::move(process)} {}
        ~FakeChild() override
        {
            if (m_process->exit_thread.joinable())
            {
                m_process->exit_thread.join();
            }
        }

        void terminate() override
        {
            m_process->terminated = true;
            if (m_process->async_exit)
            {
                m_process->exit_thread = std::thread{[process = m_process] {
                    std::this_thread::sleep_for(std::chrono::milliseconds{30});
                    process->exit(1);
                }};
            }
            else
            {
                m_process->exit(1);
            }
        }

    private:
        std::shared_ptr<FakeProcess> m_process;
    };

    struct FakeLauncherState
    {
        std::vector<std::shared_ptr<FakeProcess>> launched;
        bool fail = false;
        bool async_exit = false;
    };

    class FakeLauncher : public ac_srv::core::ProcessLauncher
    {
    public:
        explicit FakeLauncher(std::shared_ptr<FakeLauncherState> state) : m_state{std::move(state)} {}

        std::unique_ptr<ac_srv::core::ChildProcess> launch(const ProcessSpec& spec, ProcessEvents events) override
        {
            if (m_state->fail)
            {
                throw ac_srv::core::ProcessError{"The system cannot find the file specified"};
            }
            auto process = std::make_shared<FakeProcess>();
            process->spec = spec;
            process->events = std::move(events);
            process->async_exit = m_state->async_exit;
            m_state->launched.push_back(process);
            return std::make_unique<FakeChild>(process);
        }

    private:
        std::shared_ptr<FakeLauncherState> m_state;
    };

    // ---- Fixtures --------------------------------------------------------------------------

    std::string read_file(const fs::path& file)
    {
        std::ifstream in{file, std::ios::binary};
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }

    struct Fixture
    {
        TempDir game_root;
        TempDir presets;
        std::shared_ptr<FakeLauncherState> processes = std::make_shared<FakeLauncherState>();
        ServerRuntime runtime{std::make_unique<FakeLauncher>(processes)};

        Fixture()
        {
            make_game_root(game_root.path());
            write_file(game_root / "system" / "data" / "surfaces.ini", "[SURFACE_0]\n");
            add_car(game_root.path(), "abarth500");
            write_file(game_root / "content" / "cars" / "abarth500" / "data.acd", "ACD");
            add_track(game_root.path(), "magione");
            write_file(game_root / "content" / "tracks" / "magione" / "models.ini", "[MODEL_0]\n");
            write_file(game_root / "content" / "tracks" / "magione" / "data" / "surfaces.ini", "[SURFACE_0]\n");
        }

        InstanceLaunch launch(const std::string& id, const std::string& name, std::uint16_t port = 9600)
        {
            PresetConfig config;
            config.server_cfg = "[SERVER]\nNAME=" + name + "\nCARS=abarth500\nTRACK=magione\nCONFIG_TRACK=\nUDP_PORT=" +
                                std::to_string(port) + "\nTCP_PORT=" + std::to_string(port) + "\n";
            config.entry_list = "[CAR_0]\nMODEL=abarth500\nSKIN=red\n";
            return {id, config, game_root.path(), presets / id / "runtime"};
        }
    };

    std::vector<std::string> process_lines(const std::vector<ConsoleLine>& lines)
    {
        std::vector<std::string> result;
        for (const auto& line : lines)
        {
            if (line.source != ConsoleSource::Manager)
            {
                result.push_back(line.text);
            }
        }
        return result;
    }

    // Collects the preset ids the runtime reports status changes for.
    struct ChangeLog
    {
        std::mutex mutex;
        std::vector<std::string> ids;

        void attach(ServerRuntime& runtime)
        {
            runtime.on_change([this](const std::string& id) {
                std::scoped_lock lock{mutex};
                ids.push_back(id);
            });
        }
        std::vector<std::string> take()
        {
            std::scoped_lock lock{mutex};
            return std::exchange(ids, {});
        }
    };
}

TEST_CASE("Starting a Server Preset stages its Runtime Stage and runs the Game Root's acServer.exe in it", "[runtime]")
{
    Fixture f;
    ChangeLog changes;
    changes.attach(f.runtime);
    const auto launch = f.launch("club", "Club Race");

    f.runtime.start(launch);

    REQUIRE(f.processes->launched.size() == 1);
    const auto& spec = f.processes->launched[0]->spec;
    CHECK(spec.executable == f.game_root / "server" / "acServer.exe");
    CHECK(spec.arguments == std::vector<std::string>{"-c", "cfg/server_cfg.ini", "-e", "cfg/entry_list.ini"});
    CHECK(spec.working_directory == launch.stage_folder);

    CHECK(read_file(launch.stage_folder / "cfg" / "server_cfg.ini").find("NAME=Club Race\n") != std::string::npos);
    CHECK(read_file(launch.stage_folder / "cfg" / "entry_list.ini") == launch.config.entry_list);
    CHECK(fs::is_regular_file(launch.stage_folder / "content" / "cars" / "abarth500" / "data.acd"));
    CHECK(fs::is_directory(launch.stage_folder / "results"));
    CHECK_FALSE(fs::exists(f.game_root / "server" / "cfg")); // the Game Root is never written

    const auto state = f.runtime.state("club");
    CHECK(state.status == InstanceStatus::Running);
    CHECK(state.stage == launch.stage_folder);
    CHECK(f.runtime.is_running("club"));
    CHECK(f.runtime.running_count() == 1);
    CHECK(f.runtime.running_ids() == std::vector<std::string>{"club"});
    CHECK(changes.take() == std::vector<std::string>{"club"});
}

TEST_CASE("Several presets run at once, each in its own Runtime Stage", "[runtime]")
{
    Fixture f;
    const auto club = f.launch("club", "Club Race", 9600);
    const auto league = f.launch("league", "League Night", 9700);

    f.runtime.start(club);
    f.runtime.start(league);

    REQUIRE(f.processes->launched.size() == 2);
    CHECK(f.processes->launched[0]->spec.working_directory == club.stage_folder);
    CHECK(f.processes->launched[1]->spec.working_directory == league.stage_folder);
    CHECK(read_file(club.stage_folder / "cfg" / "server_cfg.ini").find("NAME=Club Race\n") != std::string::npos);
    CHECK(read_file(league.stage_folder / "cfg" / "server_cfg.ini").find("NAME=League Night\n") != std::string::npos);
    CHECK(f.runtime.running_count() == 2);

    f.processes->launched[0]->print(ConsoleSource::Stdout, "club output\n");
    f.processes->launched[1]->print(ConsoleSource::Stdout, "league output\n");
    CHECK(process_lines(f.runtime.console("club")->lines_after()) == std::vector<std::string>{"club output"});
    CHECK(process_lines(f.runtime.console("league")->lines_after()) == std::vector<std::string>{"league output"});

    f.runtime.stop("club");
    CHECK(f.processes->launched[0]->terminated);
    CHECK_FALSE(f.processes->launched[1]->terminated);
    CHECK(f.runtime.state("club").status == InstanceStatus::Stopped);
    CHECK(f.runtime.state("league").status == InstanceStatus::Running);
    CHECK(f.runtime.running_ids() == std::vector<std::string>{"league"});
}

TEST_CASE("A Server Instance's stdout and stderr reach the preset's Console Stream", "[runtime][console]")
{
    Fixture f;
    f.runtime.start(f.launch("club", "Club Race"));
    auto& process = *f.processes->launched[0];

    process.print(ConsoleSource::Stdout, "Assetto Corsa Dedicated Server\nServer sta");
    process.print(ConsoleSource::Stderr, "warning on stderr\n");
    process.print(ConsoleSource::Stdout, "rted\nlast words without a line break");
    process.exit(0);

    const auto console = f.runtime.console("club");
    const auto lines = console->lines_after();
    CHECK(process_lines(lines) == std::vector<std::string>{"Assetto Corsa Dedicated Server", "warning on stderr", "Server started",
                                                           "last words without a line break"});
    // The manager notes when the instance started and ended.
    REQUIRE(lines.size() >= 2);
    CHECK(lines.front().source == ConsoleSource::Manager);
    CHECK(lines.back().source == ConsoleSource::Manager);

    // The stream survives a restart, so the previous run stays readable.
    f.runtime.start(f.launch("club", "Club Race"));
    CHECK(f.runtime.console("club") == console);
    CHECK(console->last_sequence() > lines.back().sequence);
}

TEST_CASE("Stopping a Server Instance ends its process and returns the preset to Stopped", "[runtime]")
{
    Fixture f;
    ChangeLog changes;
    changes.attach(f.runtime);
    f.processes->async_exit = GENERATE(false, true); // the exit may arrive after terminate() returns
    f.runtime.start(f.launch("club", "Club Race"));
    changes.take();

    f.runtime.stop("club");

    CHECK(f.processes->launched[0]->terminated);
    const auto state = f.runtime.state("club");
    CHECK(state.status == InstanceStatus::Stopped);
    CHECK(state.error.empty());
    CHECK(f.runtime.running_count() == 0);
    CHECK(changes.take() == std::vector<std::string>{"club"});

    // Stopping again, or a preset that never ran, changes nothing.
    f.runtime.stop("club");
    f.runtime.stop("never-started");
    CHECK(f.runtime.state("never-started").status == InstanceStatus::Stopped);
    CHECK(changes.take().empty());
}

TEST_CASE("An acServer that ends on its own leaves the preset in Error with its exit code", "[runtime]")
{
    Fixture f;
    ChangeLog changes;
    changes.attach(f.runtime);
    f.runtime.start(f.launch("club", "Club Race"));
    changes.take();

    f.processes->launched[0]->print(ConsoleSource::Stdout, "ERROR: cannot bind TCP port 9600\n");
    f.processes->launched[0]->exit(3);

    const auto state = f.runtime.state("club");
    CHECK(state.status == InstanceStatus::Error);
    CHECK(state.exit_code == 3);
    CHECK(state.error.find('3') != std::string::npos);
    CHECK_FALSE(f.runtime.is_running("club"));
    CHECK(f.runtime.running_count() == 0);
    CHECK(changes.take() == std::vector<std::string>{"club"});

    const auto lines = f.runtime.console("club")->lines_after();
    CHECK(lines.back().source == ConsoleSource::Manager);
    CHECK(lines.back().severity == ConsoleSeverity::Error);

    // Stopping a crashed instance keeps the error visible; starting again clears it.
    f.runtime.stop("club");
    CHECK(f.runtime.state("club").status == InstanceStatus::Error);
    f.runtime.start(f.launch("club", "Club Race"));
    CHECK(f.runtime.state("club").status == InstanceStatus::Running);
    CHECK(f.runtime.state("club").error.empty());
    CHECK_FALSE(f.runtime.state("club").exit_code);
}

TEST_CASE("A preset whose acServer cannot be launched ends in Error without a running instance", "[runtime]")
{
    Fixture f;
    f.processes->fail = true;

    f.runtime.start(f.launch("club", "Club Race"));

    const auto state = f.runtime.state("club");
    CHECK(state.status == InstanceStatus::Error);
    CHECK(state.error.find("cannot find the file") != std::string::npos);
    CHECK(f.runtime.running_count() == 0);
    CHECK(f.runtime.console("club")->lines_after().back().severity == ConsoleSeverity::Error);
}

TEST_CASE("A preset whose Runtime Stage cannot be written ends in Error before anything is launched", "[runtime]")
{
    Fixture f;
    auto launch = f.launch("club", "Club Race");
    write_file(f.presets / "blocker", "a file where the preset folder should be");
    launch.stage_folder = f.presets / "blocker" / "runtime";

    f.runtime.start(launch);

    CHECK(f.processes->launched.empty());
    CHECK(f.runtime.state("club").status == InstanceStatus::Error);
    CHECK_FALSE(f.runtime.state("club").error.empty());
}

TEST_CASE("A running preset is not started twice; Restart restages it with the current configuration", "[runtime]")
{
    Fixture f;
    f.runtime.start(f.launch("club", "Club Race"));
    CHECK_THROWS_AS(f.runtime.start(f.launch("club", "Club Race")), ac_srv::core::RuntimeError);
    CHECK(f.processes->launched.size() == 1);

    write_file(f.presets / "club" / "runtime" / "results" / "race.json", "{}");
    const auto renamed = f.launch("club", "Club Race (night)");
    f.runtime.restart(renamed);

    REQUIRE(f.processes->launched.size() == 2);
    CHECK(f.processes->launched[0]->terminated);
    CHECK_FALSE(f.processes->launched[1]->terminated);
    CHECK(f.runtime.state("club").status == InstanceStatus::Running);
    CHECK(read_file(renamed.stage_folder / "cfg" / "server_cfg.ini").find("NAME=Club Race (night)\n") != std::string::npos);
    CHECK(read_file(renamed.stage_folder / "results" / "race.json") == "{}");

    // Restarting a stopped preset simply starts it.
    f.runtime.restart(f.launch("league", "League Night", 9700));
    CHECK(f.runtime.running_count() == 2);
}

TEST_CASE("Stop All and closing the runtime shut every Server Instance down cleanly", "[runtime]")
{
    Fixture f;
    f.processes->async_exit = true;
    f.runtime.start(f.launch("a", "A", 9600));
    f.runtime.start(f.launch("b", "B", 9700));
    f.runtime.start(f.launch("c", "C", 9800));
    f.processes->launched[2]->exit(1); // already crashed
    REQUIRE(f.runtime.running_count() == 2);

    f.runtime.stop_all();

    CHECK(f.runtime.running_count() == 0);
    CHECK(f.processes->launched[0]->terminated);
    CHECK(f.processes->launched[1]->terminated);
    CHECK(f.runtime.state("a").status == InstanceStatus::Stopped);
    CHECK(f.runtime.state("c").status == InstanceStatus::Error);

    // Destroying the runtime ends instances that still run.
    auto processes = std::make_shared<FakeLauncherState>();
    {
        ServerRuntime runtime{std::make_unique<FakeLauncher>(processes)};
        runtime.start(f.launch("d", "D", 9900));
    }
    REQUIRE(processes->launched.size() == 1);
    CHECK(processes->launched[0]->terminated);
    CHECK(processes->launched[0]->exited);
}

// ---- Win32 Process adapter -------------------------------------------------------------------

namespace
{
    fs::path command_interpreter()
    {
        char* value = nullptr;
        std::size_t size = 0;
        _dupenv_s(&value, &size, "ComSpec");
        fs::path path = value ? fs::path{value} : fs::path{"C:\\Windows\\System32\\cmd.exe"};
        std::free(value);
        return path;
    }

    struct RecordedRun
    {
        std::mutex mutex;
        std::condition_variable done;
        std::string out;
        std::string err;
        std::optional<int> exit_code;

        ProcessEvents events()
        {
            return {
                [this](ConsoleSource source, std::string_view bytes) {
                    std::scoped_lock lock{mutex};
                    (source == ConsoleSource::Stderr ? err : out).append(bytes);
                },
                [this](int code) {
                    std::scoped_lock lock{mutex};
                    exit_code = code;
                    done.notify_all();
                },
            };
        }

        bool wait(std::chrono::seconds timeout)
        {
            std::unique_lock lock{mutex};
            return done.wait_for(lock, timeout, [this] { return exit_code.has_value(); });
        }
    };
}

TEST_CASE("The Win32 launcher delivers a real child process's stdout, stderr and exit code", "[runtime][process]")
{
    TempDir work;
    write_file(work / "hello.txt", "from the working directory");
    auto launcher = ac_srv::core::make_process_launcher();
    RecordedRun run;

    auto child = launcher->launch({command_interpreter(), {"/d", "/c", "type hello.txt & echo. & echo oops 1>&2 & exit /b 7"}, work.path()},
                                  run.events());

    REQUIRE(run.wait(std::chrono::seconds{20}));
    std::scoped_lock lock{run.mutex};
    CHECK(run.out.find("from the working directory") != std::string::npos);
    CHECK(run.err.find("oops") != std::string::npos);
    CHECK(run.exit_code == 7);
}

TEST_CASE("The Win32 launcher terminates a real child process on request", "[runtime][process]")
{
    TempDir work;
    auto launcher = ac_srv::core::make_process_launcher();
    RecordedRun run;
    auto child = launcher->launch({command_interpreter(), {"/d", "/c", "echo started & ping -n 60 127.0.0.1 > nul"}, work.path()},
                                  run.events());

    const auto begin = std::chrono::steady_clock::now();
    child->terminate();
    REQUIRE(run.wait(std::chrono::seconds{20}));
    CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds{10});

    // A missing executable cannot be launched.
    CHECK_THROWS_AS(launcher->launch({work / "missing" / "acServer.exe", {}, work.path()}, RecordedRun{}.events()),
                    ac_srv::core::ProcessError);
}
