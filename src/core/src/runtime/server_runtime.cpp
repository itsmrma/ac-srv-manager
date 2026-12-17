#include <ac_srv/core/runtime/server_runtime.hpp>

#include <ac_srv/core/stage_export.hpp>

#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>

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

        struct Instance
        {
            InstanceState state;
            std::shared_ptr<ConsoleStream> console = std::make_shared<ConsoleStream>();
            std::unique_ptr<ChildProcess> process;
            std::uint64_t generation = 0; // identifies the current process in its events
            bool starting = false;        // a start is staging or launching
            bool stop_requested = false;
        };
    }

    struct ServerRuntime::Shared
    {
        std::unique_ptr<ProcessLauncher> launcher;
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
            {
                std::scoped_lock lock{mutex};
                auto& inst = instance(id);
                if (inst.generation != generation || inst.state.status != InstanceStatus::Running)
                {
                    return;
                }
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
            notify(id);
        }

        // Records a failed start and lets listeners know.
        void fail(const std::string& id, std::string error)
        {
            {
                std::scoped_lock lock{mutex};
                auto& inst = instance(id);
                inst.starting = false;
                inst.state.status = InstanceStatus::Error;
                inst.state.error = std::move(error);
                inst.console->append_line(ConsoleSource::Manager, "Error: " + inst.state.error);
            }
            notify(id);
        }
    };

    ServerRuntime::ServerRuntime(std::unique_ptr<ProcessLauncher> launcher) : m_shared{std::make_shared<Shared>()}
    {
        m_shared->launcher = std::move(launcher);
    }

    ServerRuntime::~ServerRuntime()
    {
        stop_all();
        std::vector<std::unique_ptr<ChildProcess>> processes;
        {
            std::scoped_lock lock{m_shared->mutex};
            m_shared->listener = nullptr;
            for (auto& [id, inst] : m_shared->instances)
            {
                processes.push_back(std::move(inst.process));
            }
        }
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
        try
        {
            refresh_runtime_stage(plan_runtime_stage(launch.config, launch.game_root), launch.stage_folder);
        }
        catch (const std::exception& e)
        {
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
        }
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

        child->terminate();

        std::unique_ptr<ChildProcess> ended;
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
            }
        }
        ended.reset();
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

    void ServerRuntime::on_change(std::function<void(const std::string&)> listener)
    {
        std::scoped_lock lock{m_shared->mutex};
        m_shared->listener = std::move(listener);
    }
}
