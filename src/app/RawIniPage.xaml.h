#pragma once

#include "RawIniPage.g.h"
#include "PresetSession.h"

#include <vector>

namespace winrt::AcSrvApp::implementation
{
    // Raw INI & Diff: the rendered server_cfg.ini, entry_list.ini and csp_extra_options.ini of
    // the active Server Preset (editable, auto-saved to the Draft State) beside a live unified
    // diff against the Committed Snapshot.
    struct RawIniPage : RawIniPageT<RawIniPage>
    {
        RawIniPage();

    private:
        struct FileEditor
        {
            std::string ac_srv::core::PresetConfig::*text;
            Microsoft::UI::Xaml::Controls::TextBox box{nullptr};
        };

        void LoadFiles();
        void UpdateDiff();

        std::vector<FileEditor> m_editors;
        std::int64_t m_subscription{};
        bool m_loading{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct RawIniPage : RawIniPageT<RawIniPage, implementation::RawIniPage>
    {
    };
}
