#pragma once

#include <ac_srv/core/preset_store.hpp>
#include <ac_srv/core/runtime/console_stream.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // ---- Process adapter ---------------------------------------------------------------------
    // The one OS boundary of the Server Runtime that tests replace with a fake child process.

    struct ProcessSpec
    {
        std::filesystem::path executable;
        std::vector<std::string> arguments; // UTF-8, quoted by the launcher as needed
        std::filesystem::path working_directory;
    };

    struct ProcessEvents
    {
        // Raw stdout/stderr bytes, from any thread, in order per stream.
        std::function<void(ConsoleSource, std::string_view)> output;
        // Once, after every byte of output was delivered, with the process exit code.
        std::function<void(int exit_code)> exited;
    };

    // A launched child process. Destroying it ends the process if it still runs and waits until no
    // more events are delivered; never destroy it from inside one of its own events.
    class ChildProcess
    {
    public:
        virtual ~ChildProcess() = default;
        // Ends the process (and anything it started); `exited` follows, possibly before this returns.
        virtual void terminate() = 0;
    };

    class ProcessError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    class ProcessLauncher
    {
    public:
        virtual ~ProcessLauncher() = default;
        // Starts the process; throws ProcessError when it cannot be started.
        virtual std::unique_ptr<ChildProcess> launch(const ProcessSpec& spec, ProcessEvents events) = 0;
    };

    // Win32 launcher: CreateProcessW without a console window, stdout/stderr pipes read on
    // background threads, and a kill-on-close Job Object so no acServer outlives the application.
    [[nodiscard]] std::unique_ptr<ProcessLauncher> make_process_launcher();

    // ---- Server Runtime ------------------------------------------------------------------------

    enum class InstanceStatus
    {
        Stopped,
        Running,
        Error, // could not be staged or started, or acServer ended on its own
    };

    struct InstanceState
    {
        InstanceStatus status = InstanceStatus::Stopped;
        std::string error;              // why the instance is in Error, UTF-8
        std::optional<int> exit_code;   // of the last process, once it ended
        std::filesystem::path stage;    // Runtime Stage of the last start
    };

    // What a Server Instance runs: the preset's configuration, staged from the Game Root.
    struct InstanceLaunch
    {
        std::string preset_id;
        PresetConfig config;
        std::filesystem::path game_root;
        std::filesystem::path stage_folder; // the preset's Runtime Stage (PresetStore::runtime_stage_dir)
    };

    class RuntimeError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    // Supervises concurrent Server Instances, one per Server Preset (ADR 0002). Starting a preset
    // restages its Runtime Stage and runs <Game Root>/server/acServer.exe in it with
    // "-c cfg/server_cfg.ini -e cfg/entry_list.ini"; the Game Root is never written. Output goes to
    // the preset's Console Stream, which lives as long as the runtime.
    //
    // Thread-safe. Destroying the runtime stops every instance.
    class ServerRuntime
    {
    public:
        explicit ServerRuntime(std::unique_ptr<ProcessLauncher> launcher);
        ~ServerRuntime();
        ServerRuntime(const ServerRuntime&) = delete;
        ServerRuntime& operator=(const ServerRuntime&) = delete;

        // Stages and launches the preset. Staging or launch failures leave the instance in Error
        // (see state()); throws RuntimeError only when the preset is already running.
        void start(const InstanceLaunch& launch);
        // Ends the preset's process and waits for it; nothing happens when it is not running.
        void stop(std::string_view preset_id);
        // Stops the preset when it runs, then starts it with the given configuration.
        void restart(const InstanceLaunch& launch);
        void stop_all();

        [[nodiscard]] InstanceState state(std::string_view preset_id) const;
        [[nodiscard]] bool is_running(std::string_view preset_id) const;
        [[nodiscard]] std::size_t running_count() const;
        [[nodiscard]] std::vector<std::string> running_ids() const;

        // The preset's Console Stream (created empty on first use), kept across restarts.
        [[nodiscard]] std::shared_ptr<ConsoleStream> console(std::string_view preset_id);

        // Called with the preset id after every status change, from any thread, without locks held.
        void on_change(std::function<void(const std::string&)> listener);

    private:
        struct Shared;
        std::shared_ptr<Shared> m_shared;
    };
}
