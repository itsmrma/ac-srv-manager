#include "pch.h"
#include "DashboardPage.xaml.h"
#if __has_include("DashboardPage.g.cpp")
#include "DashboardPage.g.cpp"
#endif

#include "Dialogs.h"
#include "FilePickers.h"
#include "LibraryService.h"
#include "PreflightUi.h"
#include "RuntimeUi.h"
#include "ServerRuntimeService.h"
#include "Strings.h"

#include <ac_srv/core/preflight.hpp>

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
    // A file or folder name made from a preset name: characters Windows forbids become '_'.
    std::wstring SafeFileName(std::string const& name)
    {
        std::wstring result{to_hstring(name)};
        for (auto& c : result)
        {
            if (c < 32 || std::wstring_view{L"<>:\"/\\|?*"}.find(c) != std::wstring_view::npos)
            {
                c = L'_';
            }
        }
        while (!result.empty() && (result.back() == L' ' || result.back() == L'.'))
        {
            result.pop_back();
        }
        return result.empty() ? std::wstring{L"server"} : result;
    }

    // `parent`/`name`, or `name (2)`, `name (3)`, ... when that already exists.
    std::filesystem::path UniqueChild(std::filesystem::path const& parent, std::wstring const& name)
    {
        auto candidate = parent / name;
        for (int n = 2; std::filesystem::exists(candidate); ++n)
        {
            candidate = parent / (name + L" (" + std::to_wstring(n) + L")");
        }
        return candidate;
    }

    UIElement TextWithContent(hstring const& text, UIElement const& content)
    {
        StackPanel panel;
        panel.Spacing(12);
        TextBlock body;
        body.Text(text);
        body.TextWrapping(TextWrapping::WrapWholeWords);
        panel.Children().Append(body);
        panel.Children().Append(content);
        return panel;
    }

    // One row of the preset list: icon, name, an "active" / "unsaved changes" caption and the
    // status of its Server Instance.
    UIElement MakeRow(ac_srv::core::PresetSummary const& preset, bool active, bool modified)
    {
        Grid row;
        row.ColumnSpacing(12);
        row.Padding(ThicknessHelper::FromLengths(0, 8, 0, 8));
        ColumnDefinition iconColumn;
        iconColumn.Width(GridLengthHelper::Auto());
        row.ColumnDefinitions().Append(iconColumn);
        row.ColumnDefinitions().Append(ColumnDefinition{});
        ColumnDefinition statusColumn;
        statusColumn.Width(GridLengthHelper::Auto());
        row.ColumnDefinitions().Append(statusColumn);

        auto const status = ::AcSrvApp::RuntimeUi::StatusPill(preset.id).as<FrameworkElement>();
        Grid::SetColumn(status, 2);
        status.Margin(ThicknessHelper::FromLengths(0, 0, 12, 0));
        row.Children().Append(status);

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
        ImportText().Text(Get(std::wstring_view{L"Dashboard_Import"}));
        ExportText().Text(Get(std::wstring_view{L"Dashboard_Export"}));
        for (auto const& [button, label] : {std::pair{NewButton(), NewText()}, std::pair{DuplicateButton(), DuplicateText()},
                                            std::pair{RenameButton(), RenameText()}, std::pair{DeleteButton(), DeleteText()}})
        {
            Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(button, label.Text());
        }
        StartText().Text(Get(std::wstring_view{L"Runtime_Start"}));
        StopText().Text(Get(std::wstring_view{L"Runtime_Stop"}));
        RestartText().Text(Get(std::wstring_view{L"Runtime_Restart"}));
        for (auto const& [button, label] : {std::pair{StartButton(), StartText()}, std::pair{StopButton(), StopText()},
                                            std::pair{RestartButton(), RestartText()}})
        {
            Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(button, label.Text());
        }
        StartButton().Click([this](auto&&, auto&&) { OnStart(); });
        StopButton().Click([this](auto&&, auto&&) { OnStop(); });
        RestartButton().Click([this](auto&&, auto&&) { OnRestart(); });
        Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(ImportButton(), ImportText().Text());
        Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(ExportButton(), ExportText().Text());
        ImportIniItem().Text(Get(std::wstring_view{L"Dashboard_ImportIni"}));
        ImportCmItem().Text(Get(std::wstring_view{L"Dashboard_ImportCm"}));
        ExportWindowsFolderItem().Text(Get(std::wstring_view{L"Dashboard_ExportWindowsFolder"}));
        ExportWindowsZipItem().Text(Get(std::wstring_view{L"Dashboard_ExportWindowsZip"}));
        ExportLinuxFolderItem().Text(Get(std::wstring_view{L"Dashboard_ExportLinuxFolder"}));
        ExportLinuxZipItem().Text(Get(std::wstring_view{L"Dashboard_ExportLinuxZip"}));
        ImportIniItem().Click([this](auto&&, auto&&) { OnImportIni(); });
        ImportCmItem().Click([this](auto&&, auto&&) { OnImportContentManager(); });
        using ac_srv::core::ServerPlatform;
        ExportWindowsFolderItem().Click([this](auto&&, auto&&) { OnExport(ServerPlatform::Windows, false); });
        ExportWindowsZipItem().Click([this](auto&&, auto&&) { OnExport(ServerPlatform::Windows, true); });
        ExportLinuxFolderItem().Click([this](auto&&, auto&&) { OnExport(ServerPlatform::Linux, false); });
        ExportLinuxZipItem().Click([this](auto&&, auto&&) { OnExport(ServerPlatform::Linux, true); });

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
            m_runtimeToken = ::AcSrvApp::ServerRuntimeService::Current().Changed([this] { RebuildList(); });
            RebuildList();
        });
        Unloaded([this](auto&&, auto&&) {
            PresetSession::Current().Unsubscribe(m_subscription);
            ::AcSrvApp::ServerRuntimeService::Current().Changed(m_runtimeToken);
        });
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
        UpdateRunning();
    }

    void DashboardPage::UpdateRunning()
    {
        RunningText().Text(::AcSrvApp::RuntimeUi::RunningSummary(::AcSrvApp::ServerRuntimeService::Current().RunningCount()));
    }

    void DashboardPage::UpdateCommands()
    {
        auto const id = SelectedId();
        auto const hasSelection = !id.empty();
        auto& runtime = ::AcSrvApp::ServerRuntimeService::Current();
        auto const running = hasSelection && runtime.IsRunning(id);
        auto const busy = hasSelection && runtime.IsBusy(id);
        StartButton().IsEnabled(hasSelection && !running && !busy);
        StopButton().IsEnabled(running && !busy);
        RestartButton().IsEnabled(running && !busy);
        DuplicateButton().IsEnabled(hasSelection);
        RenameButton().IsEnabled(hasSelection);
        ExportButton().IsEnabled(hasSelection && !m_exporting);
        // Keep at least one preset so the workspace always has an active Server Preset; a running
        // preset keeps its Runtime Stage in use.
        DeleteButton().IsEnabled(hasSelection && !running && !busy && PresetSession::Current().Presets().size() > 1);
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

    fire_and_forget DashboardPage::OnImportIni()
    {
        auto lifetime = get_strong();
        std::optional<std::filesystem::path> initialFolder;
        if (auto const root = ::AcSrvApp::LibraryService::Current().GameRoot(); root && std::filesystem::is_directory(*root / "server" / "cfg"))
        {
            initialFolder = *root / "server" / "cfg";
        }
        using ::AcSrvApp::FilePickers::PickOpenFile;
        auto const serverCfg = PickOpenFile(XamlRoot(), Get(std::wstring_view{L"Import_ServerCfgTitle"}),
                                            {{L"server_cfg.ini", L"*.ini"}, {L"*.*", L"*.*"}}, initialFolder, L"server_cfg.ini");
        if (!serverCfg)
        {
            co_return;
        }
        auto const entryList = PickOpenFile(XamlRoot(), Get(std::wstring_view{L"Import_EntryListTitle"}),
                                            {{L"entry_list.ini", L"*.ini"}, {L"*.*", L"*.*"}}, serverCfg->parent_path(), L"entry_list.ini");
        if (!entryList)
        {
            co_return;
        }
        ac_srv::core::ImportedPreset imported;
        try
        {
            imported = ac_srv::core::import_server_cfg_pair(*serverCfg, *entryList);
        }
        catch (std::exception const& e)
        {
            ShowError(to_hstring(e.what()));
            co_return;
        }
        co_await FinishImport(std::move(imported));
    }

    fire_and_forget DashboardPage::OnImportContentManager()
    {
        auto lifetime = get_strong();
        auto const root = ::AcSrvApp::LibraryService::Current().GameRoot();
        std::vector<ac_srv::core::ContentManagerPreset> presets;
        if (root)
        {
            presets = ac_srv::core::find_content_manager_presets(*root);
        }

        ListView list;
        list.SelectionMode(ListViewSelectionMode::Single);
        list.MaxHeight(320);
        for (auto const& preset : presets)
        {
            StackPanel row;
            row.Padding(ThicknessHelper::FromLengths(0, 6, 0, 6));
            TextBlock name;
            name.Text(to_hstring(preset.name));
            name.Style(Application::Current().Resources().Lookup(box_value(L"BodyStrongTextBlockStyle")).as<Microsoft::UI::Xaml::Style>());
            TextBlock folder;
            folder.Text(preset.folder.wstring());
            folder.Style(Application::Current().Resources().Lookup(box_value(L"CaptionTextBlockStyle")).as<Microsoft::UI::Xaml::Style>());
            folder.Foreground(Application::Current().Resources().Lookup(box_value(L"TextFillColorSecondaryBrush")).as<Media::Brush>());
            row.Children().Append(name);
            row.Children().Append(folder);
            ListViewItem item;
            item.Content(row);
            Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(item, to_hstring(preset.name));
            list.Items().Append(item);
        }

        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(Get(std::wstring_view{L"Import_CmTitle"})));
        auto const description = Get(std::wstring_view{presets.empty() ? L"Import_CmNone" : L"Import_CmDescription"});
        dialog.Content(TextWithContent(description, list));
        dialog.PrimaryButtonText(Get(std::wstring_view{L"Import_CmImport"}));
        dialog.SecondaryButtonText(Get(std::wstring_view{L"Import_CmBrowse"}));
        dialog.CloseButtonText(Get(std::wstring_view{L"Dialog_Cancel"}));
        dialog.DefaultButton(ContentDialogButton::Primary);
        dialog.IsPrimaryButtonEnabled(false);
        list.SelectionChanged([dialog, list](auto&&, auto&&) { dialog.IsPrimaryButtonEnabled(list.SelectedIndex() >= 0); });

        auto const result = co_await dialog.ShowAsync();
        std::optional<std::filesystem::path> folder;
        if (result == ContentDialogResult::Primary && list.SelectedIndex() >= 0)
        {
            folder = presets[static_cast<std::size_t>(list.SelectedIndex())].folder;
        }
        else if (result == ContentDialogResult::Secondary)
        {
            std::optional<std::filesystem::path> initial;
            if (root)
            {
                initial = *root / "server" / "presets";
            }
            folder = ::AcSrvApp::FilePickers::PickFolder(XamlRoot(), Get(std::wstring_view{L"Import_CmBrowseTitle"}), initial);
        }
        if (!folder)
        {
            co_return;
        }

        ac_srv::core::ImportedPreset imported;
        try
        {
            imported = ac_srv::core::import_content_manager_preset(*folder);
        }
        catch (std::exception const& e)
        {
            ShowError(to_hstring(e.what()));
            co_return;
        }
        co_await FinishImport(std::move(imported));
    }

    Windows::Foundation::IAsyncAction DashboardPage::FinishImport(ac_srv::core::ImportedPreset imported)
    {
        auto lifetime = get_strong();
        auto const initialName = imported.name.empty() ? Get(std::wstring_view{L"Dashboard_NewDefaultName"}) : to_hstring(imported.name);
        auto const name = co_await ::AcSrvApp::Dialogs::PromptForName(XamlRoot(), Get(std::wstring_view{L"Import_NameTitle"}), initialName);
        if (name.empty())
        {
            co_return;
        }
        try
        {
            PresetSession::Current().Import(to_string(name), imported.config);
        }
        catch (std::exception const& e)
        {
            ShowError(to_hstring(e.what()));
        }
    }

    fire_and_forget DashboardPage::OnExport(ac_srv::core::ServerPlatform platform, bool zip)
    {
        auto lifetime = get_strong();
        auto const id = SelectedId();
        auto& session = PresetSession::Current();
        auto const it = std::ranges::find(session.Presets(), id, &ac_srv::core::PresetSummary::id);
        if (it == session.Presets().end())
        {
            co_return;
        }
        auto const presetName = it->name;
        auto const gameRoot = ::AcSrvApp::LibraryService::Current().GameRoot();
        if (!gameRoot)
        {
            ShowError(Get(std::wstring_view{L"Export_NoGameRoot"}));
            co_return;
        }

        bool const isLinux = platform == ac_srv::core::ServerPlatform::Linux;
        ac_srv::core::PresetConfig config;
        ac_srv::core::PreflightReport report;
        try
        {
            config = session.WorkingOf(id);
            report = ::AcSrvApp::PreflightUi::Run(config, id, isLinux ? ac_srv::core::PreflightTarget::ExportLinux
                                                                    : ac_srv::core::PreflightTarget::ExportWindows);
        }
        catch (std::exception const& e)
        {
            ShowError(to_hstring(e.what()));
            co_return;
        }

        // Errors block the export; warnings ask for confirmation.
        if (!report.issues.empty())
        {
            ContentDialog dialog;
            dialog.XamlRoot(XamlRoot());
            dialog.Title(box_value(Get(std::wstring_view{report.blocking() ? L"Export_BlockedTitle" : L"Export_WarningsTitle"})));
            dialog.Content(TextWithContent(Get(std::wstring_view{report.blocking() ? L"Export_BlockedMessage" : L"Export_WarningsMessage"}),
                                           ::AcSrvApp::PreflightUi::IssueList(report)));
            if (report.blocking())
            {
                dialog.CloseButtonText(Get(std::wstring_view{L"Dialog_Ok"}));
            }
            else
            {
                dialog.PrimaryButtonText(Get(std::wstring_view{L"Export_Anyway"}));
                dialog.CloseButtonText(Get(std::wstring_view{L"Dialog_Cancel"}));
                dialog.DefaultButton(ContentDialogButton::Close);
            }
            if (co_await dialog.ShowAsync() != ContentDialogResult::Primary || report.blocking())
            {
                co_return;
            }
        }

        auto const baseName = SafeFileName(presetName) + (isLinux ? L"-linux" : L"-windows");
        std::filesystem::path destination;
        if (zip)
        {
            auto const picked = ::AcSrvApp::FilePickers::PickSaveFile(XamlRoot(), Get(std::wstring_view{L"Export_SaveZipTitle"}),
                                                                      {{L"ZIP", L"*.zip"}}, baseName + L".zip", L"zip");
            if (!picked)
            {
                co_return;
            }
            destination = *picked;
        }
        else
        {
            auto const parent = ::AcSrvApp::FilePickers::PickFolder(XamlRoot(), Get(std::wstring_view{L"Export_PickFolderTitle"}));
            if (!parent)
            {
                co_return;
            }
            destination = UniqueChild(*parent, baseName);
        }

        m_exporting = true;
        UpdateCommands();
        std::string error;
        apartment_context uiThread;
        co_await resume_background();
        try
        {
            auto const plan = ac_srv::core::plan_server_package(config, *gameRoot, platform);
            if (zip)
            {
                ac_srv::core::write_stage_zip(plan, destination);
            }
            else
            {
                ac_srv::core::write_stage_folder(plan, destination);
            }
        }
        catch (std::exception const& e)
        {
            error = e.what();
        }
        co_await uiThread;
        m_exporting = false;
        UpdateCommands();

        if (!error.empty())
        {
            ShowError(to_hstring(error));
            co_return;
        }
        ContentDialog done;
        done.XamlRoot(XamlRoot());
        done.Title(box_value(Get(std::wstring_view{L"Export_DoneTitle"})));
        TextBlock body;
        body.Text(Format(L"Export_DoneMessage", hstring{destination.wstring()}));
        body.TextWrapping(TextWrapping::Wrap);
        body.IsTextSelectionEnabled(true);
        done.Content(body);
        done.CloseButtonText(Get(std::wstring_view{L"Dialog_Ok"}));
        co_await done.ShowAsync();
    }

    fire_and_forget DashboardPage::OnStart()
    {
        auto lifetime = get_strong();
        co_await ::AcSrvApp::ServerRuntimeService::Current().StartAsync(XamlRoot(), SelectedId());
    }

    fire_and_forget DashboardPage::OnStop()
    {
        auto lifetime = get_strong();
        co_await ::AcSrvApp::ServerRuntimeService::Current().StopAsync(SelectedId());
    }

    fire_and_forget DashboardPage::OnRestart()
    {
        auto lifetime = get_strong();
        co_await ::AcSrvApp::ServerRuntimeService::Current().RestartAsync(XamlRoot(), SelectedId());
    }

    fire_and_forget DashboardPage::ShowError(hstring message)
    {
        auto lifetime = get_strong();
        co_await ::AcSrvApp::Dialogs::ShowError(XamlRoot(), message);
    }
}
