#pragma once

#include "DashboardPage.g.h"
#include "PresetSession.h"

#include <ac_srv/core/preset_import.hpp>
#include <ac_srv/core/stage/stage_export.hpp>

namespace winrt::AcSrvApp::implementation
{
    // Server Preset overview: create, select, duplicate, rename and delete presets.
    // Selecting a preset here switches the active preset shown in the title bar.
    struct DashboardPage : DashboardPageT<DashboardPage>
    {
        DashboardPage();

    private:
        void RebuildList();
        void UpdateCommands();
        std::string SelectedId();

        fire_and_forget OnNew();
        fire_and_forget OnDuplicate();
        fire_and_forget OnRename();
        fire_and_forget OnDelete();
        fire_and_forget OnImportIni();
        fire_and_forget OnImportContentManager();
        Windows::Foundation::IAsyncAction FinishImport(ac_srv::core::ImportedPreset imported);
        fire_and_forget OnExport(ac_srv::core::ServerPlatform platform, bool zip);
        fire_and_forget ShowError(hstring message);
        fire_and_forget OnStart();
        fire_and_forget OnStop();
        fire_and_forget OnRestart();
        void UpdateRunning();

        std::int64_t m_subscription{};
        winrt::event_token m_runtimeToken{};
        bool m_updatingList{};
        bool m_rebuildQueued{};
        bool m_exporting{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct DashboardPage : DashboardPageT<DashboardPage, implementation::DashboardPage>
    {
    };
}
