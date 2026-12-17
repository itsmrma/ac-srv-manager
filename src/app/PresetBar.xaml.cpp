#include "pch.h"
#include "PresetBar.xaml.h"
#if __has_include("PresetBar.g.cpp")
#include "PresetBar.g.cpp"
#endif

#include "Dialogs.h"
#include "Strings.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;

namespace winrt::AcSrvApp::implementation
{
    PresetBar::PresetBar()
    {
        InitializeComponent();

        using ::AcSrvApp::Strings::Get;
        ModifiedText().Text(Get(std::wstring_view{L"Preset_Unsaved"}));
        SaveText().Text(Get(std::wstring_view{L"Preset_Save"}));
        RevertText().Text(Get(std::wstring_view{L"Preset_Revert"}));
        ToolTipService::SetToolTip(PresetPicker(), box_value(Get(std::wstring_view{L"Preset_SwitcherTooltip"})));
        ToolTipService::SetToolTip(RevertButton(), box_value(Get(std::wstring_view{L"Preset_RevertTooltip"})));
        Automation::AutomationProperties::SetName(PresetPicker(), Get(std::wstring_view{L"Preset_SwitcherTooltip"}));
        Automation::AutomationProperties::SetName(SaveButton(), SaveText().Text());
        Automation::AutomationProperties::SetName(RevertButton(), RevertText().Text());

        PresetPicker().SelectionChanged([this](auto&&, auto&&) {
            if (m_updatingPicker)
            {
                return;
            }
            auto const item = PresetPicker().SelectedItem().try_as<ComboBoxItem>();
            if (!item)
            {
                return;
            }
            try
            {
                PresetSession::Current().Select(to_string(unbox_value<hstring>(item.Tag())));
            }
            catch (std::exception const& e)
            {
                ShowError(to_hstring(e.what()));
            }
        });

        SaveButton().Click([this](auto&&, auto&&) {
            try
            {
                PresetSession::Current().Save();
            }
            catch (std::exception const& e)
            {
                ShowError(to_hstring(e.what()));
            }
        });

        RevertButton().Click([this](auto&&, auto&&) {
            try
            {
                PresetSession::Current().Revert();
            }
            catch (std::exception const& e)
            {
                ShowError(to_hstring(e.what()));
            }
        });

        Loaded([this](auto&&, auto&&) {
            m_subscription = PresetSession::Current().Subscribe([this](PresetChange change) { Refresh(change); });
            Refresh(PresetChange::All);
        });
        Unloaded([this](auto&&, auto&&) { PresetSession::Current().Unsubscribe(m_subscription); });
    }

    void PresetBar::Refresh(PresetChange change)
    {
        if (::AcSrvApp::HasFlag(change, PresetChange::List))
        {
            RebuildPicker();
        }
        UpdateStatus();
    }

    void PresetBar::RebuildPicker()
    {
        auto const& session = PresetSession::Current();
        std::vector<std::pair<std::string, std::string>> shown;
        for (auto const& preset : session.Presets())
        {
            shown.emplace_back(preset.id, preset.name);
        }
        if (shown == m_shown)
        {
            return; // same presets: UpdateStatus() moves the selection if needed
        }
        m_shown = std::move(shown);

        m_updatingPicker = true;
        auto items = PresetPicker().Items();
        items.Clear();
        for (auto const& preset : session.Presets())
        {
            ComboBoxItem item;
            item.Content(box_value(to_hstring(preset.name)));
            item.Tag(box_value(to_hstring(preset.id)));
            items.Append(item);
            if (preset.id == session.ActiveId())
            {
                PresetPicker().SelectedItem(item);
            }
        }
        m_updatingPicker = false;
    }

    void PresetBar::UpdateStatus()
    {
        auto const modified = PresetSession::Current().IsModified();
        ModifiedIndicator().Visibility(modified ? Visibility::Visible : Visibility::Collapsed);
        SaveButton().IsEnabled(modified);
        RevertButton().IsEnabled(modified);

        // Keep the picker on the active preset (e.g. after a switch from the Dashboard).
        auto const active = to_hstring(PresetSession::Current().ActiveId());
        for (auto const& entry : PresetPicker().Items())
        {
            auto const item = entry.as<ComboBoxItem>();
            if (unbox_value<hstring>(item.Tag()) == active && PresetPicker().SelectedItem() != item)
            {
                m_updatingPicker = true;
                PresetPicker().SelectedItem(item);
                m_updatingPicker = false;
            }
        }
    }

    fire_and_forget PresetBar::ShowError(hstring message)
    {
        auto lifetime = get_strong();
        co_await ::AcSrvApp::Dialogs::ShowError(XamlRoot(), message);
    }
}
