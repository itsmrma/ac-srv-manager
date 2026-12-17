#include "pch.h"
#include "LibraryService.h"

#include <ac_srv/core/library/game_root_settings.hpp>
#include <ac_srv/core/product.hpp>

#include <ShlObj.h>

#include <thread>

namespace AcSrvApp
{
    namespace library = ac_srv::core::library;

    namespace
    {
        std::filesystem::path LocalAppDataFolder()
        {
            PWSTR raw = nullptr;
            std::filesystem::path folder;
            if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &raw)))
            {
                folder = raw;
            }
            ::CoTaskMemFree(raw);
            if (folder.empty()) folder = std::filesystem::temp_directory_path();
            const auto name = ac_srv::core::product_info().name;
            return folder / std::filesystem::path{std::string{name}};
        }

        // Progress reported by scanner threads, read on the UI thread.
        struct ProgressState
        {
            std::atomic<std::size_t> scanned{0};
            std::atomic<std::size_t> total{0};
            std::atomic<bool> posted{false};
        };

        ProgressState& Progress()
        {
            static ProgressState state;
            return state;
        }
    }

    std::filesystem::path AppDataFolder()
    {
        return LocalAppDataFolder();
    }

    LibraryService& LibraryService::Current()
    {
        // Intentionally leaked: background refresh threads may still finish during shutdown.
        static auto* service = new LibraryService();
        return *service;
    }

    void LibraryService::Initialize(winrt::Microsoft::UI::Dispatching::DispatcherQueue const& dispatcher)
    {
        if (m_library) return;
        m_dispatcher = dispatcher;
        m_dataFolder = AppDataFolder();
        m_settingsFile = m_dataFolder / L"library_settings.json";
        try
        {
            m_library = std::make_unique<library::ModLibrary>(m_dataFolder / L"library.sqlite3");
        }
        catch (std::exception const& e)
        {
            // Cache unavailable: index in memory only for this session.
            m_error = e.what();
            m_library = std::make_unique<library::ModLibrary>(std::filesystem::path{L":memory:"});
        }

        m_setupRequired = library::game_root_setup_required(m_settingsFile);
        if (!m_setupRequired)
        {
            m_gameRoot = library::load_saved_game_root(m_settingsFile);
            m_library->load_cached(*m_gameRoot); // instant startup from the SQLite index
            StartRefresh(library::RefreshMode::Incremental);
        }
    }

    bool LibraryService::SetupRequired() const
    {
        return m_setupRequired;
    }

    std::optional<std::filesystem::path> LibraryService::GameRoot() const
    {
        return m_gameRoot;
    }

    void LibraryService::SelectGameRoot(std::filesystem::path const& root)
    {
        library::save_game_root(m_settingsFile, root);
        m_gameRoot = root;
        m_setupRequired = !library::inspect_game_root(root).is_valid();
        Notify();
        Refresh(library::RefreshMode::Full);
    }

    void LibraryService::Refresh(library::RefreshMode mode)
    {
        if (!m_gameRoot || !m_library) return;
        if (m_refreshing)
        {
            if (!m_queued || mode == library::RefreshMode::Full) m_queued = mode;
            return;
        }
        StartRefresh(mode);
    }

    std::vector<library::GameRootInspection> LibraryService::DetectGameRoots() const
    {
        try
        {
            const auto steam = library::make_registry_steam_locator();
            return library::detect_game_roots(*steam);
        }
        catch (...)
        {
            return {};
        }
    }

    LibraryService::Status LibraryService::CurrentStatus() const
    {
        Status status;
        status.refreshing = m_refreshing;
        status.scanned = Progress().scanned;
        status.total = Progress().total;
        if (m_library)
        {
            status.cars = m_library->cars().size();
            status.tracks = m_library->tracks().size();
            status.weather = m_library->weather_profiles().size();
            status.diagnostics = m_library->diagnostics().size();
        }
        status.last = m_last;
        status.error = m_error;
        return status;
    }

    void LibraryService::StartRefresh(library::RefreshMode mode)
    {
        m_refreshing = true;
        m_error.clear();
        Progress().scanned = 0;
        Progress().total = 0;
        Notify();

        std::thread([this, root = *m_gameRoot, mode] {
            std::optional<library::RefreshSummary> summary;
            std::string error;
            try
            {
                summary = m_library->refresh(root, mode, [this](std::size_t scanned, std::size_t total) {
                    Progress().scanned = scanned;
                    Progress().total = total;
                    // Coalesce progress updates: at most one pending UI notification.
                    if (!Progress().posted.exchange(true))
                    {
                        m_dispatcher.TryEnqueue([this] {
                            Progress().posted = false;
                            if (m_refreshing) Notify();
                        });
                    }
                });
            }
            catch (std::exception const& e)
            {
                error = e.what();
            }

            m_dispatcher.TryEnqueue([this, summary, error] {
                m_refreshing = false;
                if (summary) m_last = summary;
                m_error = error;
                Notify();
                if (auto queued = std::exchange(m_queued, std::nullopt))
                {
                    Refresh(*queued);
                }
            });
        }).detach();
    }

    void LibraryService::Notify()
    {
        m_changed();
    }
}
