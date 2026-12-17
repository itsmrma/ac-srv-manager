// Server Runtime: concurrent Server Instances in isolated Runtime Stages, driven through the
// injected Process adapter (a fake child process) and real temporary directories. The production
// Win32 launcher is exercised against the Windows command interpreter.
#include <catch_amalgamated.hpp>

#include "library_fixtures.hpp"

#include <ac_srv/core/config/blacklist.hpp>
#include <ac_srv/core/config/server_settings.hpp>
#include <ac_srv/core/preset_store.hpp>
#include <ac_srv/core/runtime/kunos_udp.hpp>
#include <ac_srv/core/runtime/server_runtime.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>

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
        bool supports_exit_request = false; // request_exit() can be delivered
        bool honors_exit_request = false;   // ...and the process then ends by itself
        std::atomic<bool> exit_requested{false};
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

        bool request_exit() override
        {
            if (!m_process->supports_exit_request)
            {
                return false;
            }
            m_process->exit_requested = true;
            if (m_process->honors_exit_request)
            {
                m_process->exit(0);
            }
            return true;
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
        bool supports_exit_request = false;
        bool honors_exit_request = false;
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
            process->supports_exit_request = m_state->supports_exit_request;
            process->honors_exit_request = m_state->honors_exit_request;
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


// ---- Live telemetry, HTTP INFO and the UDP Plugin Relay --------------------------------------

namespace
{
    class LoopbackPeer
    {
    public:
        explicit LoopbackPeer(std::uint16_t port = 0)
        {
            WSADATA data;
            WSAStartup(MAKEWORD(2, 2), &data);
            m_socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            auto a = address(port);
            REQUIRE(::bind(m_socket, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0);
            int length = sizeof a;
            getsockname(m_socket, reinterpret_cast<sockaddr*>(&a), &length);
            m_port = ntohs(a.sin_port);
            const DWORD t = 2000;
            setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof t);
        }
        ~LoopbackPeer()
        {
            closesocket(m_socket);
            WSACleanup();
        }
        std::uint16_t port() const { return m_port; }
        void send(std::uint16_t to, const ac_srv::core::Datagram& d)
        {
            auto a = address(to);
            ::sendto(m_socket, reinterpret_cast<const char*>(d.data()), static_cast<int>(d.size()), 0, reinterpret_cast<sockaddr*>(&a), sizeof a);
        }
        std::optional<ac_srv::core::Datagram> receive()
        {
            ac_srv::core::Datagram buffer(4096);
            const int n = ::recvfrom(m_socket, reinterpret_cast<char*>(buffer.data()), 4096, 0, nullptr, nullptr);
            if (n < 0) return std::nullopt;
            buffer.resize(static_cast<std::size_t>(n));
            return buffer;
        }
    private:
        static sockaddr_in address(std::uint16_t port)
        {
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_port = htons(port);
            inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
            return a;
        }
        SOCKET m_socket;
        std::uint16_t m_port = 0;
    };

    class InfoResponder : public ac_srv::core::HttpClient
    {
    public:
        std::atomic<int> polls{0};
        std::atomic<unsigned> last_port{0};
        std::optional<std::string> get(const std::string&, std::uint16_t port, const std::string& path) override
        {
            ++polls;
            last_port = port;
            if (path != "/INFO") return std::nullopt;
            return std::string{R"({"name":"Club Race","clients":1,"maxclients":8,"session":0,"timeleft":300})"};
        }
    };

    std::uint16_t free_udp_port()
    {
        LoopbackPeer probe;
        return probe.port();
    }

    std::string staged_cfg(const InstanceLaunch& launch)
    {
        return read_file(launch.stage_folder / "cfg" / "server_cfg.ini");
    }

    std::uint16_t port_of(const std::string& value)
    {
        return static_cast<std::uint16_t>(std::stoi(value.substr(value.rfind(':') + 1)));
    }

    bool eventually(const std::function<bool()>& condition)
    {
        for (int i = 0; i < 300; ++i)
        {
            if (condition()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
        }
        return false;
    }

    ac_srv::core::Datagram wide_text(std::uint8_t id, std::initializer_list<std::string_view> fields_after_car, int car)
    {
        // CHAT: id, car, wide string
        ac_srv::core::Datagram d{id, static_cast<std::uint8_t>(car)};
        for (const auto field : fields_after_car)
        {
            d.push_back(static_cast<std::uint8_t>(field.size()));
            for (const char c : field)
            {
                d.insert(d.end(), {static_cast<std::uint8_t>(c), 0, 0, 0});
            }
        }
        return d;
    }

    ac_srv::core::Datagram new_connection(int car, std::string_view name, std::string_view guid)
    {
        ac_srv::core::Datagram d{51};
        auto wide = [&d](std::string_view text) {
            d.push_back(static_cast<std::uint8_t>(text.size()));
            for (const char c : text) d.insert(d.end(), {static_cast<std::uint8_t>(c), 0, 0, 0});
        };
        wide(name);
        wide(guid);
        d.push_back(static_cast<std::uint8_t>(car));
        d.push_back(9);
        for (const char c : std::string_view{"abarth500"}) d.push_back(static_cast<std::uint8_t>(c));
        d.push_back(3);
        for (const char c : std::string_view{"red"}) d.push_back(static_cast<std::uint8_t>(c));
        return d;
    }

    struct LiveFixture : Fixture
    {
        std::shared_ptr<InfoResponder> info = std::make_shared<InfoResponder>();
        ServerRuntime live_runtime{std::make_unique<FakeLauncher>(processes), ac_srv::core::RuntimeOptions{info, std::chrono::milliseconds{20}}};
    };
}

TEST_CASE("The staged server_cfg.ini binds acServer to the UDP Plugin Relay without changing the preset", "[runtime][relay]")
{
    LiveFixture f;
    auto launch = f.launch("club", "Club Race");
    launch.config.server_cfg += "UDP_PLUGIN_LOCAL_PORT=0\nUDP_PLUGIN_ADDRESS=\nHTTP_PORT=8181\n";
    const auto original = launch.config;

    f.live_runtime.start(launch);

    const auto staged = staged_cfg(launch);
    const auto local = ac_srv::core::server_setting_value(staged, "UDP_PLUGIN_LOCAL_PORT");
    const auto address = ac_srv::core::server_setting_value(staged, "UDP_PLUGIN_ADDRESS");
    CHECK(local != "0");
    CHECK(address.rfind("127.0.0.1:", 0) == 0);
    CHECK(launch.config == original);

    // HTTP INFO is polled on the preset's HTTP_PORT and shows up as live status.
    REQUIRE(eventually([&] {
        const auto live = f.live_runtime.live("club");
        return live && live->health == ac_srv::core::ServerHealth::Healthy;
    }));
    CHECK(f.info->last_port == 8181);
    CHECK(f.live_runtime.live("club")->info->time_left_s == 300);

    f.live_runtime.stop("club");
    CHECK_FALSE(f.live_runtime.live("club").has_value());
}

TEST_CASE("Live telemetry and admin commands flow through the relay of a running instance", "[runtime][relay]")
{
    LiveFixture f;
    const auto launch = f.launch("club", "Club Race");
    f.live_runtime.start(launch);
    const auto staged = staged_cfg(launch);
    LoopbackPeer acserver{port_of(":" + ac_srv::core::server_setting_value(staged, "UDP_PLUGIN_LOCAL_PORT"))};
    const auto relay_port = port_of(ac_srv::core::server_setting_value(staged, "UDP_PLUGIN_ADDRESS"));

    acserver.send(relay_port, new_connection(2, "Ann", "76561198000000001"));
    acserver.send(relay_port, wide_text(57, {"hi all"}, 2));
    REQUIRE(eventually([&] {
        const auto live = f.live_runtime.live("club");
        return live && live->drivers.size() == 1 && live->chat.size() == 1;
    }));
    CHECK(f.live_runtime.live("club")->drivers[0].name == "Ann");
    CHECK(f.live_runtime.live("club")->chat[0].text == "hi all");
    CHECK(*acserver.receive() == ac_srv::core::encode_get_session_info()); // asked for the running session

    CHECK(f.live_runtime.next_session("club"));
    CHECK(*acserver.receive() == ac_srv::core::encode_next_session());
    CHECK(f.live_runtime.restart_session("club"));
    CHECK(*acserver.receive() == ac_srv::core::encode_restart_session());
    CHECK(f.live_runtime.broadcast_chat("club", "welcome"));
    CHECK(*acserver.receive() == ac_srv::core::encode_broadcast_chat("welcome"));
    CHECK(f.live_runtime.send_chat("club", 2, "psst"));
    CHECK(*acserver.receive() == ac_srv::core::encode_send_chat(2, "psst"));
    CHECK(f.live_runtime.kick("club", 2));
    CHECK(*acserver.receive() == ac_srv::core::encode_kick_user(2));

    CHECK_FALSE(f.live_runtime.kick("league", 2)); // not running
    CHECK_FALSE(f.live_runtime.live("league").has_value());
}

TEST_CASE("An External UDP Plugin keeps working next to the built-in monitoring", "[runtime][relay]")
{
    LiveFixture f;
    LoopbackPeer plugin;
    const auto original_local_port = free_udp_port();
    auto launch = f.launch("club", "Club Race");
    launch.config.server_cfg += "UDP_PLUGIN_LOCAL_PORT=" + std::to_string(original_local_port) +
                                "\nUDP_PLUGIN_ADDRESS=127.0.0.1:" + std::to_string(plugin.port()) + "\n";
    const auto original = launch.config;
    f.live_runtime.start(launch);
    REQUIRE(f.live_runtime.state("club").status == InstanceStatus::Running);

    const auto staged = staged_cfg(launch);
    const auto staged_local = static_cast<std::uint16_t>(std::stoi(ac_srv::core::server_setting_value(staged, "UDP_PLUGIN_LOCAL_PORT")));
    const auto relay_port = port_of(ac_srv::core::server_setting_value(staged, "UDP_PLUGIN_ADDRESS"));
    CHECK(staged_local != original_local_port);
    CHECK(launch.config == original); // the preset keeps the user's plugin endpoints

    LoopbackPeer acserver{staged_local};
    const ac_srv::core::Datagram unknown{250, 1, 2, 3};
    acserver.send(relay_port, new_connection(0, "Bob", "76561198000000002"));
    acserver.send(relay_port, unknown);
    const auto first = plugin.receive();
    const auto second = plugin.receive();
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    CHECK(*first == new_connection(0, "Bob", "76561198000000002"));
    CHECK(*second == unknown);
    REQUIRE(eventually([&] {
        const auto live = f.live_runtime.live("club");
        return live && live->drivers.size() == 1;
    }));

    // The plugin addresses acServer at the port it always used.
    CHECK(*acserver.receive() == ac_srv::core::encode_get_session_info()); // the monitor's own first request
    plugin.send(original_local_port, ac_srv::core::encode_send_chat(0, "from plugin"));
    CHECK(*acserver.receive() == ac_srv::core::encode_send_chat(0, "from plugin"));
}

TEST_CASE("A plugin local port that is already taken leaves the preset in Error", "[runtime][relay]")
{
    LiveFixture f;
    LoopbackPeer occupant;
    LoopbackPeer plugin;
    auto launch = f.launch("club", "Club Race");
    launch.config.server_cfg += "UDP_PLUGIN_LOCAL_PORT=" + std::to_string(occupant.port()) +
                                "\nUDP_PLUGIN_ADDRESS=127.0.0.1:" + std::to_string(plugin.port()) + "\n";

    f.live_runtime.start(launch);

    CHECK(f.live_runtime.state("club").status == InstanceStatus::Error);
    CHECK(f.processes->launched.empty());
    CHECK(f.live_runtime.state("club").error.find(std::to_string(occupant.port())) != std::string::npos);
}

TEST_CASE("Banning a connected driver kicks them and persists their GUID to the Blacklist and the active stage", "[runtime][relay]")
{
    LiveFixture f;
    ac_srv::core::PresetStore store{f.presets.path() / "store"};
    const auto id = store.create("Club Race");
    auto launch = f.launch(id, "Club Race");
    launch.stage_folder = store.runtime_stage_dir(id);
    f.live_runtime.start(launch);
    const auto staged = staged_cfg(launch);
    LoopbackPeer acserver{port_of(":" + ac_srv::core::server_setting_value(staged, "UDP_PLUGIN_LOCAL_PORT"))};
    acserver.send(port_of(ac_srv::core::server_setting_value(staged, "UDP_PLUGIN_ADDRESS")),
                  new_connection(4, "Cy", "76561198000000004"));
    REQUIRE(eventually([&] {
        const auto live = f.live_runtime.live(id);
        return live && live->drivers.size() == 1;
    }));

    CHECK(*acserver.receive() == ac_srv::core::encode_get_session_info());

    const auto guid = f.live_runtime.ban(id, 4, store);

    REQUIRE(guid.has_value());
    CHECK(*guid == "76561198000000004");
    CHECK(*acserver.receive() == ac_srv::core::encode_kick_user(4)); // kicked at once
    CHECK(ac_srv::core::Blacklist::parse(read_file(launch.stage_folder / "blacklist.txt")).entries() ==
          std::vector<std::string>{"76561198000000004"});
    CHECK(ac_srv::core::Blacklist::parse(store.working(id).blacklist).entries() ==
          std::vector<std::string>{"76561198000000004"});

    // A second ban of the same GUID does not duplicate it; an unknown car is only kicked.
    CHECK(f.live_runtime.ban(id, 4, store).has_value());
    CHECK(ac_srv::core::Blacklist::parse(store.working(id).blacklist).entries().size() == 1);
    CHECK_FALSE(f.live_runtime.ban(id, 9, store).has_value());
    CHECK_FALSE(f.live_runtime.ban("never-started", 1, store).has_value());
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

TEST_CASE("Stopping a Server Instance first asks acServer to exit and only kills it when it does not follow", "[runtime]")
{
    Fixture f;
    f.processes->supports_exit_request = true;

    SECTION("a process that follows the request is not terminated")
    {
        f.processes->honors_exit_request = true;
        f.runtime.start(f.launch("club", "Club Race"));

        f.runtime.stop("club");

        CHECK(f.processes->launched[0]->exit_requested);
        CHECK_FALSE(f.processes->launched[0]->terminated);
        CHECK(f.runtime.state("club").status == InstanceStatus::Stopped);
        CHECK(f.runtime.state("club").error.empty());
    }

    SECTION("a process that ignores the request is terminated after the grace period")
    {
        ServerRuntime impatient{std::make_unique<FakeLauncher>(f.processes),
                                ac_srv::core::RuntimeOptions{nullptr, std::chrono::milliseconds{2000}, std::chrono::milliseconds{50}}};
        impatient.start(f.launch("club", "Club Race"));

        impatient.stop("club");

        CHECK(f.processes->launched[0]->exit_requested);
        CHECK(f.processes->launched[0]->terminated);
        CHECK(impatient.state("club").status == InstanceStatus::Stopped);
    }
}

TEST_CASE("The Win32 launcher asks a real child process to exit with CTRL+C", "[runtime][process]")
{
    TempDir work;
    auto launcher = ac_srv::core::make_process_launcher();
    RecordedRun run;
    auto child = launcher->launch({command_interpreter(), {"/d", "/c", "echo started & ping -t 127.0.0.1 > nul"}, work.path()},
                                  run.events());

    // Wait until the child runs, so its console exists.
    for (int i = 0; i < 200; ++i)
    {
        {
            std::scoped_lock lock{run.mutex};
            if (run.out.find("started") != std::string::npos)
            {
                break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
    }
    std::this_thread::sleep_for(std::chrono::milliseconds{300});

    const auto begin = std::chrono::steady_clock::now();
    CHECK(child->request_exit());
    REQUIRE(run.wait(std::chrono::seconds{20}));
    CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds{10});
    // The interrupt ended it by itself, not through the Job Object kill (exit code 1).
    CHECK(run.exit_code != 1);
}
TEST_CASE("The Win32 launcher terminates a real child process on request", "[runtime][process]")
{
    TempDir work;
    auto launcher = ac_srv::core::make_process_launcher();
    RecordedRun run;
    auto child = launcher->launch({"C:\\Windows\\System32\\ping.exe", {"/d", "/c", "echo started & ping -n 60 127.0.0.1 > nul"}, work.path()},
                                  run.events());

    const auto begin = std::chrono::steady_clock::now();
    child->terminate();
    REQUIRE(run.wait(std::chrono::seconds{20}));
    CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds{10});

    // A missing executable cannot be launched.
    CHECK_THROWS_AS(launcher->launch({work / "missing" / "acServer.exe", {}, work.path()}, RecordedRun{}.events()),
                    ac_srv::core::ProcessError);
}
