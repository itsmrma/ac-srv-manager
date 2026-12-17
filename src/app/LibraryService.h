#pragma once

#include <ac_srv/core/library/game_root.hpp>
#include <ac_srv/core/library/mod_library.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace AcSrvApp
{
    // %LocalAppData%\ac-srv-manager: the application's own data (library cache, settings).
    std::filesystem::path AppDataFolder();

    // App-wide owner of the Mod Library: the saved Game Root, the cached index and
    // background Library Refresh runs. Lives for the whole process; use from the UI thread.
    class LibraryService
    {
    public:
        static LibraryService& Current();

        // Opens the cache, loads the saved Game Root's cached index and starts an
        // incremental refresh in the background. Call once from the UI thread.
        void Initialize(winrt::Microsoft::UI::Dispatching::DispatcherQueue const& dispatcher);

        // True while no valid Game Root is saved (first run, or the folder went away).
        [[nodiscard]] bool SetupRequired() const;
        [[nodiscard]] std::optional<std::filesystem::path> GameRoot() const;

        // Saves the Game Root and rebuilds the Mod Library from it (full rescan).
        void SelectGameRoot(std::filesystem::path const& root);

        // Library Refresh. A request made while a refresh runs is queued (a Full request wins).
        void Refresh(ac_srv::core::library::RefreshMode mode);

        // Steam auto-detection through the registry (blocking; quick).
        [[nodiscard]] std::vector<ac_srv::core::library::GameRootInspection> DetectGameRoots() const;

        struct Status
        {
            bool refreshing = false;
            std::size_t scanned = 0; // progress of the running refresh
            std::size_t total = 0;
            std::size_t cars = 0;
            std::size_t tracks = 0;
            std::size_t weather = 0;
            std::size_t diagnostics = 0;
            std::optional<ac_srv::core::library::RefreshSummary> last;
            std::string error; // last refresh failure, UTF-8
        };
        [[nodiscard]] Status CurrentStatus() const;

        [[nodiscard]] ac_srv::core::library::ModLibrary const& Library() const { return *m_library; }

        // Raised on the UI thread whenever the Game Root, the index or the refresh state changes.
        winrt::event_token Changed(winrt::delegate<> const& handler) { return m_changed.add(handler); }
        void Changed(winrt::event_token const& token) noexcept { m_changed.remove(token); }

    private:
        LibraryService() = default;
        void StartRefresh(ac_srv::core::library::RefreshMode mode);
        void Notify();

        std::filesystem::path m_dataFolder;
        std::filesystem::path m_settingsFile;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{nullptr};
        std::unique_ptr<ac_srv::core::library::ModLibrary> m_library;
        std::optional<std::filesystem::path> m_gameRoot;
        bool m_setupRequired = true;

        bool m_refreshing = false;
        std::optional<ac_srv::core::library::RefreshMode> m_queued;
        std::optional<ac_srv::core::library::RefreshSummary> m_last;
        std::string m_error;

        winrt::event<winrt::delegate<>> m_changed;
    };
}
