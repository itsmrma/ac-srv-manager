#pragma once

#include "ServerPage.g.h"
#include "PresetSession.h"

#include <ac_srv/core/config/server_settings.hpp>

#include <string>
#include <vector>

namespace winrt::AcSrvApp::implementation
{
    // Server: General & Network settings of the active Server Preset (server_cfg.ini [SERVER]),
    // its Welcome Message and Blacklist editors, and the Join Link helper. Every edit goes
    // through the lossless INI codec into the Draft State, so other keys are never lost.
    struct ServerPage : ServerPageT<ServerPage>
    {
        ServerPage();

    private:
        struct SettingEditor
        {
            ac_srv::core::ServerSetting const* setting{};
            Microsoft::UI::Xaml::Controls::Control control{nullptr};
            Microsoft::UI::Xaml::Controls::TextBlock error{nullptr};
        };

        void BuildSettings();
        void BuildJoinValues();
        Microsoft::UI::Xaml::Controls::Control MakeEditor(SettingEditor& editor);

        void LoadAll();
        void LoadSettings();
        void LoadBlacklist();
        void UpdateJoinLink();

        void EditSetting(std::string_view key, std::string const& value);
        void EditWelcomeMessage();
        void AddToBlacklist();
        void RemoveFromBlacklist(std::string const& entry);
        void CopyToClipboard(hstring const& text);
        fire_and_forget LookUpPublicIpAsync();

        std::vector<SettingEditor> m_editors;
        std::vector<Microsoft::UI::Xaml::Controls::TextBox> m_joinBoxes; // link, game address, HTTP address
        hstring m_rejectedGuid; // GUID text last refused by the Ban button
        std::int64_t m_subscription{};
        bool m_loading{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct ServerPage : ServerPageT<ServerPage, implementation::ServerPage>
    {
    };
}
