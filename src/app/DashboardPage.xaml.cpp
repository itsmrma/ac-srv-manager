#include "pch.h"
#include "DashboardPage.xaml.h"
#if __has_include("DashboardPage.g.cpp")
#include "DashboardPage.g.cpp"
#endif

#include "Dialogs.h"
#include "Strings.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>

#include <algorithm>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
using ::AcSrvApp::Strings::Format;
using ::AcSrvApp::Strings::Get;

namespace
{
    // One row of the preset list: icon, name, and an "active" / "unsaved changes" caption.
    UIElement MakeRow(ac_srv::core::PresetSummary const& preset, bool active, bool modified)
    {
        Grid row;
        row.ColumnSpacing(12);
        row.Padding(ThicknessHelper::FromLengths(0, 8, 0, 8));
        ColumnDefinition iconColumn;
        iconColumn.Width(GridLengthHelper::Auto());
        row.ColumnDefinitions().Append(iconColumn);
        row.ColumnDefinitions().Append(ColumnDefinition{});

        FontIcon icon;
        icon.Glyph(active ? L"\uE768" : L"\uE7F4"); // Play (active) / TVMonitor
        icon.FontSize(18);
        icon.VerticalAlignment(VerticalAlignment::Center);
        row.Children().Append(icon);

        StackPanel text;
        Grid::SetColumn(text, 1);
        TextBlock name;
        name.Text(to_hstring(preset.name));
        name.Style(Application::Current().Resources().Lookup(box_value(L"BodyStrongTextBlockStyle")).as<Style>());
        text.Children().Append(name);

        std::wstring details;
        if (active)
        {
            details = Get(std::wstring_view{L"Dashboard_Active"});
        }
        if (modified)
        {
            if (!details.empty())
            {
                details += L" \u00B7 ";
            }
            details += Get(std::wstring_view{L"Preset_Unsaved"});
        }
        if (!details.empty())
        {
            TextBlock caption;
            caption.Text(details);
            caption.Style(Application::Current().Resources().Lookup(box_value(L"CaptionTextBlockStyle")).as<Style>());
            caption.Foreground(Application::Current().Resources().Lookup(box_value(L"TextFillColorSecondaryBrush")).as<Media::Brush>());
            text.Children().Append(caption);
        }
        row.Children().Append(text);
        return row;
    }
}

namespace winrt::AcSrvApp::implementation
{
    DashboardPage::DashboardPage()
    {
        InitializeComponent();

        HeaderText().Text(Get(std::wstring_view{L"Nav_Dashboard"}));
        SubtitleText().Text(Get(std::wstring_view{L"Dashboard_Subtitle"}));
        NewText().Text(Get(std::wstring_view{L"Dashboard_New"}));
        DuplicateText().Text(Get(std::wstring_view{L"Dashboard_Duplicate"}));
        RenameText().Text(Get(std::wstring_view{L"Dashboard_Rename"}));
        DeleteText().Text(Get(std::wstring_view{L"Dashboard_Delete"}));
        for (auto const& [button, label] : {std::pair{NewButton(), NewText()}, std::pair{DuplicateButton(), DuplicateText()},
                                            std::pair{RenameButton(), RenameText()}, std::pair{DeleteButton(), DeleteText()}})
        {
            Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(button, label.Text());
        }

        NewButton().Click([this](auto&&, auto&&) { OnNew(); });
        DuplicateButton().Click([this](auto&&, auto&&) { OnDuplicate(); });
        RenameButton().Click([this](auto&&, auto&&) { OnRename(); });
        DeleteButton().Click([this](auto&&, auto&&) { OnDelete(); });

        PresetList().SelectionChanged([this](auto&&, auto&&) {
            if (m_updatingList)
            {
                return;
            }
            auto const id = SelectedId();
            if (id.empty())
            {
                return;
            }
            try
            {
                PresetSession::Current().Select(id);
            }
            catch (std::exception const& e)
            {
                ShowError(to_hstring(e.what()));
            }
        });

        Loaded([this](auto&&, auto&&) {
            m_subscription = PresetSession::Current().Subscribe([this](PresetChange change) {
                if (!::AcSrvApp::HasFlag(change, PresetChange::List) && !::AcSrvApp::HasFlag(change, PresetChange::Content))
                {
                    return;
                }
                // Rebuild after the current event (often this list's own SelectionChanged) completes.
                if (!m_rebuildQueued)
                {
                    m_rebuildQueued = true;
                    DispatcherQueue().TryEnqueue([weak = get_weak()] {
                        if (auto self = weak.get())
                        {
                            self->m_rebuildQueued = false;
                            self->RebuildList();
                        }
                    });
                }
            });
            RebuildList();
        });
        Unloaded([this](auto&&, auto&&) { PresetSession::Current().Unsubscribe(m_subscription); });
    }

    void DashboardPage::RebuildList()
    {
        auto const& session = PresetSession::Current();
        m_updatingList = true;
        auto items = PresetList().Items();
        items.Clear();
        for (auto const& preset : session.Presets())
        {
            auto const active = preset.id == session.ActiveId();
            ListViewItem item;
            item.Content(MakeRow(preset, active, session.IsModified(preset.id)));
            item.Tag(box_value(to_hstring(preset.id)));
            Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(item, to_hstring(preset.name));
            items.Append(item);
            if (active)
            {
                PresetList().SelectedItem(item);
            }
        }
        m_updatingList = false;
        UpdateCommands();
    }

    void DashboardPage::UpdateCommands()
    {
        auto const hasSelection = !SelectedId().empty();
        DuplicateButton().IsEnabled(hasSelection);
        RenameButton().IsEnabled(hasSelection);
        // Keep at least one preset so the workspace always has an active Server Preset.
        DeleteButton().IsEnabled(hasSelection && PresetSession::Current().Presets().size() > 1);
    }

    std::string DashboardPage::SelectedId()
    {
        auto const item = PresetList().SelectedItem().try_as<ListViewItem>();
        return item ? to_string(unbox_value<hstring>(item.Tag())) : std::string{};
    }

    fire_and_forget DashboardPage::OnNew()
    {
        auto lifetime = get_strong();
        auto const name = co_await ::AcSrvApp::Dialogs::PromptForName(XamlRoot(), Get(std::wstring_view{L"Dashboard_NewTitle"}),
                                                                     Get(std::wstring_view{L"Dashboard_NewDefaultName"}));
        if (name.empty())
        {
            co_return;
        }
        try
        {
            PresetSession::Current().Create(to_string(name));
        }
        catch (std::exception const& e)
        {
            ShowError(to_hstring(e.what()));
        }
    }

    fire_and_forget DashboardPage::OnDuplicate()
    {
        auto lifetime = get_strong();
        auto const id = SelectedId();
        auto const& presets = PresetSession::Current().Presets();
        auto const it = std::ranges::find(presets, id, &ac_srv::core::PresetSummary::id);
        if (it == presets.end())
        {
            co_return;
        }
        auto const name = co_await ::AcSrvApp::Dialogs::PromptForName(
            XamlRoot(), Get(std::wstring_view{L"Dashboard_DuplicateTitle"}), Format(L"Dashboard_CopyName", to_hstring(it->name)));
        if (name.empty())
        {
            co_return;
        }
        try
        {
            PresetSession::Current().Duplicate(id, to_string(name));
        }
        catch (std::exception const& e)
        {
            ShowError(to_hstring(e.what()));
        }
    }

    fire_and_forget DashboardPage::OnRename()
    {
        auto lifetime = get_strong();
        auto const id = SelectedId();
        auto const& presets = PresetSession::Current().Presets();
        auto const it = std::ranges::find(presets, id, &ac_srv::core::PresetSummary::id);
        if (it == presets.end())
        {
            co_return;
        }
        auto const name = co_await ::AcSrvApp::Dialogs::PromptForName(XamlRoot(), Get(std::wstring_view{L"Dashboard_RenameTitle"}),
                                                                     to_hstring(it->name));
        if (name.empty())
        {
            co_return;
        }
        try
        {
            PresetSession::Current().Rename(id, to_string(name));
        }
        catch (std::exception const& e)
        {
            ShowError(to_hstring(e.what()));
        }
    }

    fire_and_forget DashboardPage::OnDelete()
    {
        auto lifetime = get_strong();
        auto const id = SelectedId();
        auto const& presets = PresetSession::Current().Presets();
        auto const it = std::ranges::find(presets, id, &ac_srv::core::PresetSummary::id);
        if (it == presets.end())
        {
            co_return;
        }
        auto const confirmed = co_await ::AcSrvApp::Dialogs::Confirm(XamlRoot(), Get(std::wstring_view{L"Dashboard_DeleteTitle"}),
                                                                     Format(L"Dashboard_DeleteMessage", to_hstring(it->name)),
                                                                     Get(std::wstring_view{L"Dashboard_Delete"}));
        if (!confirmed)
        {
            co_return;
        }
        try
        {
            PresetSession::Current().Delete(id);
        }
        catch (std::exception const& e)
        {
            ShowError(to_hstring(e.what()));
        }
    }

    fire_and_forget DashboardPage::ShowError(hstring message)
    {
        auto lifetime = get_strong();
        co_await ::AcSrvApp::Dialogs::ShowError(XamlRoot(), message);
    }
}
