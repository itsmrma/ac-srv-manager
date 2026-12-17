// Win32 Process adapter of the Server Runtime.
#include <ac_srv/core/runtime/server_runtime.hpp>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <mutex>
#include <thread>
#include <vector>

namespace ac_srv::core
{
    namespace
    {
        class Handle
        {
        public:
            Handle() = default;
            explicit Handle(HANDLE handle) : m_handle{handle == INVALID_HANDLE_VALUE ? nullptr : handle} {}
            Handle(Handle&& other) noexcept : m_handle{std::exchange(other.m_handle, nullptr)} {}
            Handle& operator=(Handle&& other) noexcept
            {
                reset(std::exchange(other.m_handle, nullptr));
                return *this;
            }
            ~Handle() { reset(); }

            void reset(HANDLE handle = nullptr)
            {
                if (m_handle)
                {
                    CloseHandle(m_handle);
                }
                m_handle = handle;
            }
            [[nodiscard]] HANDLE get() const noexcept { return m_handle; }
            HANDLE* put() noexcept
            {
                reset();
                return &m_handle;
            }
            explicit operator bool() const noexcept { return m_handle != nullptr; }

        private:
            HANDLE m_handle = nullptr;
        };

        std::wstring widen(std::string_view text)
        {
            if (text.empty())
            {
                return {};
            }
            const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring wide(static_cast<std::size_t>(size), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
            return wide;
        }

        std::string narrow(std::wstring_view text)
        {
            if (text.empty())
            {
                return {};
            }
            const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
            std::string result(static_cast<std::size_t>(size), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size, nullptr, nullptr);
            return result;
        }

        std::string system_message(DWORD error)
        {
            wchar_t* buffer = nullptr;
            const auto length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                               nullptr, error, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
            std::wstring text = length ? std::wstring{buffer, length} : L"Windows error " + std::to_wstring(error);
            LocalFree(buffer);
            while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' ' || text.back() == L'.'))
            {
                text.pop_back();
            }
            return narrow(text);
        }

        [[noreturn]] void fail(const std::string& what)
        {
            throw ProcessError{what + ": " + system_message(GetLastError())};
        }

        // One argument quoted for CommandLineToArgvW / the C runtime.
        void append_argument(std::wstring& line, std::wstring_view argument)
        {
            if (!line.empty())
            {
                line += L' ';
            }
            if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring_view::npos)
            {
                line += argument;
                return;
            }
            line += L'"';
            std::size_t backslashes = 0;
            for (const wchar_t c : argument)
            {
                if (c == L'\\')
                {
                    ++backslashes;
                    continue;
                }
                line.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
                backslashes = 0;
                line += c;
            }
            line.append(backslashes * 2, L'\\');
            line += L'"';
        }

        // Delivers CTRL+C to the child, which runs on a console of its own (hidden), so nothing else
        // receives it. Only a console can send it, so this process lends itself to the child's
        // console for a moment and then returns to the console it had (a GUI application has none).
        bool send_console_interrupt(DWORD process_id)
        {
            static std::mutex console_mutex;
            std::scoped_lock lock{console_mutex};

            DWORD own_console_peers[16]{};
            const DWORD peer_count = GetConsoleProcessList(own_console_peers, 16);
            DWORD peer = 0;
            for (DWORD i = 0; i < peer_count && i < 16; ++i)
            {
                if (own_console_peers[i] != GetCurrentProcessId())
                {
                    peer = own_console_peers[i];
                }
            }

            FreeConsole();
            bool sent = false;
            // A child that has only just started has not connected to its console yet.
            bool attached = AttachConsole(process_id) != 0;
            for (int retry = 0; !attached && GetLastError() == ERROR_INVALID_HANDLE && retry < 25; ++retry)
            {
                Sleep(20);
                attached = AttachConsole(process_id) != 0;
            }
            if (attached)
            {
                SetConsoleCtrlHandler(nullptr, TRUE); // do not take the interrupt ourselves
                sent = GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0) != 0;
                // The event reaches this process too, asynchronously; stay ignoring until it did.
                Sleep(100);
                FreeConsole();
                SetConsoleCtrlHandler(nullptr, FALSE);
            }
            if (peer != 0)
            {
                AttachConsole(peer);
            }
            return sent;
        }

        class Win32Child final : public ChildProcess
        {
        public:
            Win32Child(Handle process, Handle job, Handle out, Handle err, ProcessEvents events)
                : m_process{std::move(process)}, m_job{std::move(job)}, m_events{std::move(events)}
            {
                m_waiter = std::thread{[this, out = std::move(out), err = std::move(err)]() mutable { run(std::move(out), std::move(err)); }};
            }

            ~Win32Child() override
            {
                TerminateJobObject(m_job.get(), 1);
                if (m_waiter.joinable())
                {
                    m_waiter.join();
                }
            }

            bool request_exit() override { return send_console_interrupt(GetProcessId(m_process.get())); }

            void terminate() override { TerminateJobObject(m_job.get(), 1); }

        private:
            void read(HANDLE pipe, ConsoleSource source)
            {
                std::array<char, 4096> buffer{};
                DWORD read = 0;
                while (ReadFile(pipe, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) && read != 0)
                {
                    m_events.output(source, std::string_view{buffer.data(), read});
                }
            }

            void run(Handle out, Handle err)
            {
                std::thread out_reader{[this, pipe = out.get()] { read(pipe, ConsoleSource::Stdout); }};
                std::thread err_reader{[this, pipe = err.get()] { read(pipe, ConsoleSource::Stderr); }};

                WaitForSingleObject(m_process.get(), INFINITE);
                DWORD code = 1;
                GetExitCodeProcess(m_process.get(), &code);
                // Anything the server started would keep the pipes open; end it too.
                TerminateJobObject(m_job.get(), code);

                out_reader.join();
                err_reader.join();
                m_events.exited(static_cast<int>(code));
            }

            Handle m_process;
            Handle m_job;
            ProcessEvents m_events;
            std::thread m_waiter;
        };

        class Win32Launcher final : public ProcessLauncher
        {
        public:
            std::unique_ptr<ChildProcess> launch(const ProcessSpec& spec, ProcessEvents events) override
            {
                SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
                Handle out_read, out_write, err_read, err_write;
                if (!CreatePipe(out_read.put(), out_write.put(), &inherit, 0) || !CreatePipe(err_read.put(), err_write.put(), &inherit, 0))
                {
                    fail("Cannot create the output pipes");
                }
                SetHandleInformation(out_read.get(), HANDLE_FLAG_INHERIT, 0);
                SetHandleInformation(err_read.get(), HANDLE_FLAG_INHERIT, 0);
                Handle input{CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr)};
                if (!input)
                {
                    fail("Cannot open the NUL device");
                }

                // Only this child's own pipe ends are inherited, never another instance's.
                std::array<HANDLE, 3> inherited{input.get(), out_write.get(), err_write.get()};
                SIZE_T attribute_size = 0;
                InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_size);
                std::vector<std::byte> attribute_storage(attribute_size);
                auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attribute_storage.data());
                if (!InitializeProcThreadAttributeList(attributes, 1, 0, &attribute_size))
                {
                    fail("Cannot prepare the process attributes");
                }
                struct AttributeListGuard
                {
                    LPPROC_THREAD_ATTRIBUTE_LIST list;
                    ~AttributeListGuard() { DeleteProcThreadAttributeList(list); }
                } guard{attributes};
                if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited.data(), sizeof(inherited), nullptr, nullptr))
                {
                    fail("Cannot prepare the process attributes");
                }

                STARTUPINFOEXW startup{};
                startup.StartupInfo.cb = sizeof(startup);
                startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
                startup.StartupInfo.wShowWindow = SW_HIDE;
                startup.StartupInfo.hStdInput = input.get();
                startup.StartupInfo.hStdOutput = out_write.get();
                startup.StartupInfo.hStdError = err_write.get();
                startup.lpAttributeList = attributes;

                std::wstring command_line;
                append_argument(command_line, spec.executable.wstring());
                for (const auto& argument : spec.arguments)
                {
                    append_argument(command_line, widen(argument));
                }

                const auto executable = spec.executable.wstring();
                const auto directory = spec.working_directory.wstring();
                PROCESS_INFORMATION info{};
                if (!CreateProcessW(executable.c_str(), command_line.data(), nullptr, nullptr, TRUE,
                                    CREATE_NEW_CONSOLE | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
                                    nullptr, directory.empty() ? nullptr : directory.c_str(), &startup.StartupInfo, &info))
                {
                    fail("Cannot start " + narrow(executable));
                }
                Handle process{info.hProcess};
                Handle thread{info.hThread};

                Handle job{CreateJobObjectW(nullptr, nullptr)};
                JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
                limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
                if (!job || !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)) ||
                    !AssignProcessToJobObject(job.get(), process.get()))
                {
                    const auto error = GetLastError();
                    TerminateProcess(process.get(), 1);
                    SetLastError(error);
                    fail("Cannot supervise " + narrow(executable));
                }
                ResumeThread(thread.get());

                // The child holds its own copies; closing ours lets the readers see the end of output.
                out_write.reset();
                err_write.reset();
                input.reset();
                return std::make_unique<Win32Child>(std::move(process), std::move(job), std::move(out_read), std::move(err_read),
                                                    std::move(events));
            }
        };
    }

    std::unique_ptr<ProcessLauncher> make_process_launcher()
    {
        return std::make_unique<Win32Launcher>();
    }
}
