#pragma once

#include "GameRootSettingsPanel.g.h"

#include <filesystem>

namespace winrt::AcSrvApp::implementation
{
    struct GameRootSettingsPanel : GameRootSettingsPanelT<GameRootSettingsPanel>
    {
        GameRootSettingsPanel();
        ~GameRootSettingsPanel();

        void OnChangeClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnDetectFlyoutOpening(Windows::Foundation::IInspectable const&, Windows::Foundation::IInspectable const&);

    private:
        void Update();
        void TrySelect(std::filesystem::path const& folder);

        winrt::event_token m_changedToken{};
        winrt::hstring m_error; // last rejected selection, shown until the next valid one
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct GameRootSettingsPanel : GameRootSettingsPanelT<GameRootSettingsPanel, implementation::GameRootSettingsPanel>
    {
    };
}
