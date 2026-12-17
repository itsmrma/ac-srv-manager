#include <ac_srv/core/runtime/server_runtime.hpp>

#include <ac_srv/core/config/blacklist.hpp>
#include <ac_srv/core/config/server_settings.hpp>
#include <ac_srv/core/stage/stage_export.hpp>

#include <chrono>
#include <condition_variable>
#include <fstream>
#include <sstream>
#include <map>
#include <mutex>

#include "util/files.hpp"

namespace fs = std::filesystem;

namespace ac_srv::core
{
    namespace
    {
        constexpr auto kStopTimeout = std::chrono::seconds{15};

        std::string utf8(const fs::path& path)
        {
            const auto text = path.u8string();
            return {text.begin(), text.end()};
        }

        unsigned parse_port(const std::string& text)
        {
            unsigned value = 0;
            for (const char c : text)
            {
                if (c < '0' || c > '9' || (value = value * 10 + static_cast<unsigned>(c - '0')) > 65535)
                {
                    return 0;
                }
            }
            return value;
        }

        struct Instance
        {
            InstanceState state;
            std::shared_ptr<ConsoleStream> console = std::make_shared<ConsoleStream>();
            std::unique_ptr<ChildProcess> process;
            std::shared_ptr<LiveMonitor> monitor; // alive while the process runs
            std::uint64_t generation = 0; // identifies the current process in its events
            bool starting = false;        // a start is staging or launching
            bool stop_requested = false;
        };
    }

    struct ServerRuntime::Shared
    {
        std::unique_ptr<ProcessLauncher> launcher;
        RuntimeOptions options;
        mutable std::mutex mutex;
        std::condition_variable process_ended;
        std::map<std::string, Instance, std::less<>> instances;
        std::function<void(const std::string&)> listener;

        Instance& instance(std::string_view id)
        {
            auto it = instances.find(id);
            if (it == instances.end())
            {
                it = instances.emplace(std::string{id}, Instance{}).first;
            }
            return it->second;
        }

        void notify(const std::string& id)
        {
            std::function<void(const std::string&)> callback;
            {
                std::scoped_lock lock{mutex};
                callback = listener;
            }
            if (callback)
            {
                callback(id);
            }
        }

        void on_exit(const std::string& id, std::uint64_t generation, int code)
        {
            std::shared_ptr<LiveMonitor> ended_monitor;
            {
                std::scoped_lock lock{mutex};
                auto& inst = instance(id);
                if (inst.generation != generation || inst.state.status != InstanceStatus::Running)
                {
                    return;
                }
                ended_monitor = std::move(inst.monitor);
                inst.console->flush();
                inst.state.exit_code = code;
                if (inst.stop_requested)
                {
                    inst.state.status = InstanceStatus::Stopped;
                    inst.console->append_line(ConsoleSource::Manager, "Server Instance stopped.");
                }
                else
                {
                    inst.state.status = InstanceStatus::Error;
                    inst.state.error = "acServer exited unexpectedly with exit code " + std::to_string(code) + ".";
                    inst.console->append_line(ConsoleSource::Manager, "Error: " + inst.state.error);
                }
                process_ended.notify_all();
            }
            ended_monitor.reset(); // frees the relay's loopback ports
            notify(id);
        }

        // Records a failed start and lets listeners know.
        void fail(const std::string& id, std::string error)
        {
            std::shared_ptr<LiveMonitor> dropped;
            {
                std::scoped_lock lock{mutex};
                auto& inst = instance(id);
                inst.starting = false;
                dropped = std::move(inst.monitor);
                inst.state.status = InstanceStatus::Error;
                inst.state.error = std::move(error);
                inst.console->append_line(ConsoleSource::Manager, "Error: " + inst.state.error);
            }
            notify(id);
        }
    };

    ServerRuntime::ServerRuntime(std::unique_ptr<ProcessLauncher> launcher, RuntimeOptions options)
        : m_shared{std::make_shared<Shared>()}
    {
        m_shared->launcher = std::move(launcher);
        m_shared->options = std::move(options);
        if (!m_shared->options.http)
        {
            m_shared->options.http = make_http_client();
        }
    }

    ServerRuntime::~ServerRuntime()
    {
        stop_all();
        std::vector<std::unique_ptr<ChildProcess>> processes;
        std::vector<std::shared_ptr<LiveMonitor>> monitors;
        {
            std::scoped_lock lock{m_shared->mutex};
            m_shared->listener = nullptr;
            for (auto& [id, inst] : m_shared->instances)
            {
                processes.push_back(std::move(inst.process));
                monitors.push_back(std::move(inst.monitor));
            }
        }
        monitors.clear();
        processes.clear(); // waits until no process delivers events any more
    }

    void ServerRuntime::start(const InstanceLaunch& launch)
    {
        auto& shared = *m_shared;
        const auto& id = launch.preset_id;
        std::unique_ptr<ChildProcess> previous;
        std::shared_ptr<ConsoleStream> console;
        {
            std::scoped_lock lock{shared.mutex};
            auto& inst = shared.instance(id);
            if (inst.starting || inst.state.status == InstanceStatus::Running)
            {
                throw RuntimeError{"The Server Preset " + id + " is already running"};
            }
            inst.starting = true;
            previous = std::move(inst.process);
            console = inst.console;
        }
        previous.reset();

        console->append_line(ConsoleSource::Manager, "Staging the Runtime Stage in " + utf8(launch.stage_folder) + ".");
        std::shared_ptr<LiveMonitor> monitor;
        try
        {
            auto plan = plan_runtime_stage(launch.config, launch.game_root);

            // Live telemetry: acServer talks to the UDP Plugin Relay only, in the staged copy of
            // server_cfg.ini; the preset's own plugin endpoints are honoured by the relay.
            LiveMonitorOptions monitoring;
            monitoring.relay.external_plugin_address = server_setting_value(launch.config.server_cfg, "UDP_PLUGIN_ADDRESS");
            monitoring.relay.external_local_port =
                static_cast<std::uint16_t>(parse_port(server_setting_value(launch.config.server_cfg, "UDP_PLUGIN_LOCAL_PORT")));
            monitoring.http = shared.options.http;
            monitoring.http_port = static_cast<std::uint16_t>(parse_port(server_setting_value(launch.config.server_cfg, "HTTP_PORT")));
            monitoring.poll_interval = shared.options.poll_interval;
            monitor = std::make_shared<LiveMonitor>(monitoring);
            for (auto& text : plan.texts)
            {
                if (text.path == fs::path{"cfg"} / "server_cfg.ini")
                {
                    text.text = set_server_setting(text.text, "UDP_PLUGIN_LOCAL_PORT", std::to_string(monitor->server_plugin_port()));
                    text.text = set_server_setting(text.text, "UDP_PLUGIN_ADDRESS", "127.0.0.1:" + std::to_string(monitor->relay_port()));
                }
            }
            refresh_runtime_stage(plan, launch.stage_folder);
        }
        catch (const std::exception& e)
        {
            monitor.reset();
            shared.fail(id, std::string{"The Runtime Stage could not be prepared: "} + e.what());
            return;
        }

        ProcessSpec spec;
        spec.executable = launch.game_root / "server" / "acServer.exe";
        spec.arguments = {"-c", "cfg/server_cfg.ini", "-e", "cfg/entry_list.ini"};
        spec.working_directory = launch.stage_folder;

        std::uint64_t generation = 0;
        {
            std::scoped_lock lock{shared.mutex};
            auto& inst = shared.instance(id);
            generation = ++inst.generation;
            inst.stop_requested = false;
            inst.state = {InstanceStatus::Running, {}, std::nullopt, launch.stage_folder};
            inst.monitor = monitor;
        }
        monitor.reset();
        console->append_line(ConsoleSource::Manager, "Starting " + utf8(spec.executable) + ".");

        ProcessEvents events;
        events.output = [console](ConsoleSource source, std::string_view bytes) { console->append(source, bytes); };
        events.exited = [shared = m_shared.get(), id, generation](int code) { shared->on_exit(id, generation, code); };
        std::unique_ptr<ChildProcess> child;
        try
        {
            child = shared.launcher->launch(spec, std::move(events));
        }
        catch (const std::exception& e)
        {
            shared.fail(id, std::string{"acServer could not be started: "} + e.what());
            return;
        }

        {
            std::scoped_lock lock{shared.mutex};
            auto& inst = shared.instance(id);
            inst.process = std::move(child);
            inst.starting = false;
        }
        shared.notify(id);
    }

    void ServerRuntime::stop(std::string_view preset_id)
    {
        auto& shared = *m_shared;
        ChildProcess* child = nullptr;
        std::uint64_t generation = 0;
        {
            std::scoped_lock lock{shared.mutex};
            const auto it = shared.instances.find(preset_id);
            if (it == shared.instances.end() || it->second.state.status != InstanceStatus::Running || !it->second.process)
            {
                return;
            }
            it->second.stop_requested = true;
            child = it->second.process.get();
            generation = it->second.generation;
        }

        // Ask for a clean shutdown first; kill the process (and its job) only when it does not follow.
        if (child->request_exit())
        {
            std::unique_lock lock{shared.mutex};
            auto& inst = shared.instance(preset_id);
            shared.process_ended.wait_for(lock, shared.options.stop_grace, [&] {
                return inst.generation != generation || inst.state.status != InstanceStatus::Running;
            });
        }
        bool still_running = true;
        {
            std::scoped_lock lock{shared.mutex};
            const auto& inst = shared.instance(preset_id);
            still_running = inst.generation == generation && inst.state.status == InstanceStatus::Running;
        }
        if (still_running)
        {
            child->terminate();
        }

        std::unique_ptr<ChildProcess> ended;
        std::shared_ptr<LiveMonitor> dropped_monitor;
        bool forced = false;
        {
            std::unique_lock lock{shared.mutex};
            auto& inst = shared.instance(preset_id);
            const bool ended_in_time = shared.process_ended.wait_for(lock, kStopTimeout, [&] {
                return inst.generation != generation || inst.state.status != InstanceStatus::Running;
            });
            if (!ended_in_time)
            {
                // The process did not report its end; forget it rather than block the caller.
                inst.state.status = InstanceStatus::Stopped;
                forced = true;
            }
            if (inst.generation == generation)
            {
                ended = std::move(inst.process);
                if (forced)
                {
                    dropped_monitor = std::move(inst.monitor);
                }
            }
        }
        ended.reset();
        dropped_monitor.reset();
        if (forced)
        {
            shared.notify(std::string{preset_id});
        }
    }

    void ServerRuntime::restart(const InstanceLaunch& launch)
    {
        stop(launch.preset_id);
        start(launch);
    }

    void ServerRuntime::stop_all()
    {
        for (const auto& id : running_ids())
        {
            stop(id);
        }
    }

    InstanceState ServerRuntime::state(std::string_view preset_id) const
    {
        std::scoped_lock lock{m_shared->mutex};
        const auto it = m_shared->instances.find(preset_id);
        return it == m_shared->instances.end() ? InstanceState{} : it->second.state;
    }

    bool ServerRuntime::is_running(std::string_view preset_id) const
    {
        return state(preset_id).status == InstanceStatus::Running;
    }

    std::size_t ServerRuntime::running_count() const
    {
        return running_ids().size();
    }

    std::vector<std::string> ServerRuntime::running_ids() const
    {
        std::scoped_lock lock{m_shared->mutex};
        std::vector<std::string> ids;
        for (const auto& [id, inst] : m_shared->instances)
        {
            if (inst.state.status == InstanceStatus::Running)
            {
                ids.push_back(id);
            }
        }
        return ids;
    }

    std::shared_ptr<ConsoleStream> ServerRuntime::console(std::string_view preset_id)
    {
        std::scoped_lock lock{m_shared->mutex};
        return m_shared->instance(preset_id).console;
    }

    namespace
    {
        std::shared_ptr<LiveMonitor> running_monitor(std::mutex& mutex, const auto& instances, std::string_view id)
        {
            std::scoped_lock lock{mutex};
            const auto it = instances.find(id);
            if (it == instances.end() || it->second.state.status != InstanceStatus::Running)
            {
                return nullptr;
            }
            return it->second.monitor;
        }
    }

    std::optional<LiveSnapshot> ServerRuntime::live(std::string_view preset_id) const
    {
        const auto monitor = running_monitor(m_shared->mutex, m_shared->instances, preset_id);
        return monitor ? std::optional{monitor->snapshot()} : std::nullopt;
    }

    bool ServerRuntime::broadcast_chat(std::string_view preset_id, std::string_view text)
    {
        const auto monitor = running_monitor(m_shared->mutex, m_shared->instances, preset_id);
        if (monitor) monitor->broadcast_chat(text);
        return monitor != nullptr;
    }

    bool ServerRuntime::send_chat(std::string_view preset_id, int car_id, std::string_view text)
    {
        const auto monitor = running_monitor(m_shared->mutex, m_shared->instances, preset_id);
        if (monitor) monitor->send_chat(car_id, text);
        return monitor != nullptr;
    }

    bool ServerRuntime::kick(std::string_view preset_id, int car_id)
    {
        const auto monitor = running_monitor(m_shared->mutex, m_shared->instances, preset_id);
        if (monitor) monitor->kick(car_id);
        return monitor != nullptr;
    }

    bool ServerRuntime::next_session(std::string_view preset_id)
    {
        const auto monitor = running_monitor(m_shared->mutex, m_shared->instances, preset_id);
        if (monitor) monitor->next_session();
        return monitor != nullptr;
    }

    bool ServerRuntime::restart_session(std::string_view preset_id)
    {
        const auto monitor = running_monitor(m_shared->mutex, m_shared->instances, preset_id);
        if (monitor) monitor->restart_session();
        return monitor != nullptr;
    }

    std::optional<std::string> ServerRuntime::ban(std::string_view preset_id, int car_id, PresetStore& store)
    {
        const std::string id{preset_id};
        return ban(preset_id, car_id, [&store, &id](const std::string& guid) {
            auto config = store.working(id);
            auto list = Blacklist::parse(config.blacklist);
            if (list.add(guid) == BlacklistAddResult::Added)
            {
                config.blacklist = list.render();
                store.save_draft(id, config);
            }
        });
    }

    std::optional<std::string> ServerRuntime::ban(std::string_view preset_id, int car_id,
                                                  const std::function<void(const std::string& guid)>& add_to_blacklist)
    {
        const auto monitor = running_monitor(m_shared->mutex, m_shared->instances, preset_id);
        if (!monitor)
        {
            return std::nullopt;
        }
        const auto guid = monitor->driver_guid(car_id);
        monitor->kick(car_id);
        if (!guid || !is_valid_steam64_guid(*guid))
        {
            return std::nullopt;
        }

        // The active stage: acServer reads blacklist.txt from its working directory.
        const auto stage = state(preset_id).stage / "blacklist.txt";
        auto staged = Blacklist::parse(util::read_file(stage).value_or(""));
        staged.add(*guid);
        {
            std::ofstream out{stage, std::ios::binary | std::ios::trunc};
            out << staged.render();
        }
        // Make acServer refuse the GUID for the rest of this run as well.
        monitor->admin_command("/ban_id " + std::to_string(car_id));

        add_to_blacklist(*guid);
        return guid;
    }

    void ServerRuntime::on_change(std::function<void(const std::string&)> listener)
    {
        std::scoped_lock lock{m_shared->mutex};
        m_shared->listener = std::move(listener);
    }
}
