#pragma once

#include "PresetBar.g.h"
#include "PresetSession.h"

namespace winrt::AcSrvApp::implementation
{
    // Active Server Preset switcher with the unsaved-changes indicator and Save (Ctrl+S) /
    // Revert actions, hosted in the extended title bar.
    struct PresetBar : PresetBarT<PresetBar>
    {
        PresetBar();

    private:
        void Refresh(::AcSrvApp::PresetChange change);
        void RebuildPicker();
        void UpdateStatus();
        fire_and_forget ShowError(hstring message);

        std::int64_t m_subscription{};
        bool m_updatingPicker{};
        std::vector<std::pair<std::string, std::string>> m_shown; // (id, name) in the picker
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct PresetBar : PresetBarT<PresetBar, implementation::PresetBar>
    {
    };
}
