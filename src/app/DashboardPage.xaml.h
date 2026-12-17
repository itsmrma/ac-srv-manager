#pragma once

#include "DashboardPage.g.h"
#include "PresetSession.h"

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
        fire_and_forget ShowError(hstring message);

        std::int64_t m_subscription{};
        bool m_updatingList{};
        bool m_rebuildQueued{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct DashboardPage : DashboardPageT<DashboardPage, implementation::DashboardPage>
    {
    };
}
