#include "pch.h"
#include "LiveMonitorPage.xaml.h"
#if __has_include("LiveMonitorPage.g.cpp")
#include "LiveMonitorPage.g.cpp"
#endif

#include "ConsoleLineItem.h"
#include "Dialogs.h"
#include "FilePickers.h"
#include "PresetSession.h"
#include "RuntimeUi.h"
#include "ServerRuntimeService.h"
#include "Strings.h"
#include "UiHelpers.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>

#include <algorithm>
#include <chrono>
#include <fstream>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ac_srv::core::ConsoleLine;
using ac_srv::core::ConsoleSeverity;
using ac_srv::core::ConsoleSource;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
using ::AcSrvApp::ServerRuntimeService;
using ::AcSrvApp::Strings::Format;
using ::AcSrvApp::Strings::Get;

namespace
{
    // Keep the list near the Console Stream's own capacity; older lines leave the view in batches.
    constexpr std::size_t kTrimSlack = 1000;

    Media::Brush Lookup(wchar_t const* key)
    {
        return Application::Current().Resources().Lookup(box_value(key)).as<Media::Brush>();
    }

    Windows::Foundation::IInspectable MakeItem(ConsoleLine const& line)
    {
        static auto const error = Lookup(L"SystemFillColorCriticalBrush");
        static auto const warning = Lookup(L"SystemFillColorCautionBrush");
        static auto const primary = Lookup(L"TextFillColorPrimaryBrush");
        static auto const manager = Lookup(L"AccentTextFillColorPrimaryBrush");
        static auto const errorName = Get(std::wstring_view{L"Console_SeverityError"});
        static auto const warningName = Get(std::wstring_view{L"Console_SeverityWarning"});
        static auto const infoName = Get(std::wstring_view{L"Console_SeverityInfo"});

        auto const formatted = ac_srv::core::format_console_line(line);
        auto const time = to_hstring(formatted.substr(0, formatted.find(' ')));
        hstring glyph;
        hstring name = infoName;
        Media::Brush brush = line.source == ConsoleSource::Manager ? manager : primary;
        if (line.severity == ConsoleSeverity::Error)
        {
            glyph = L"\uEA39";
            name = errorName;
            brush = error;
        }
        else if (line.severity == ConsoleSeverity::Warning)
        {
            glyph = L"\uE7BA";
            name = warningName;
            brush = warning;
        }
        else if (line.source == ConsoleSource::Manager)
        {
            glyph = L"\uE7F4"; // TVMonitor: a note from ac-srv-manager
        }
        return make<winrt::AcSrvApp::implementation::ConsoleLineItem>(time, to_hstring(line.text), glyph, name, brush);
    }
}

namespace winrt::AcSrvApp::implementation
{
    LiveMonitorPage::LiveMonitorPage()
    {
        InitializeComponent();

        HeaderText().Text(Get(std::wstring_view{L"Nav_LiveMonitor"}));
        SubtitleText().Text(Get(std::wstring_view{L"Console_Subtitle"}));
        RestartText().Text(Get(std::wstring_view{L"Runtime_Restart"}));
        SearchBox().PlaceholderText(Get(std::wstring_view{L"Console_SearchPlaceholder"}));
        InfoText().Text(Get(std::wstring_view{L"Console_Info"}));
        WarningText().Text(Get(std::wstring_view{L"Console_Warnings"}));
        ErrorText().Text(Get(std::wstring_view{L"Console_Errors"}));
        AutoScrollText().Text(Get(std::wstring_view{L"Console_AutoScroll"}));
        CopyText().Text(Get(std::wstring_view{L"Console_Copy"}));
        SaveText().Text(Get(std::wstring_view{L"Console_Save"}));

        using Microsoft::UI::Xaml::Automation::AutomationProperties;
        AutomationProperties::SetName(InstancePicker(), Get(std::wstring_view{L"Console_InstancePicker"}));
        AutomationProperties::SetName(SearchBox(), Get(std::wstring_view{L"Console_SearchPlaceholder"}));
        for (auto const& [control, label] : {std::pair<Control, TextBlock>{InfoToggle(), InfoText()}, {WarningToggle(), WarningText()},
                                             {ErrorToggle(), ErrorText()}, {AutoScrollToggle(), AutoScrollText()}, {CopyButton(), CopyText()},
                                             {SaveButton(), SaveText()}, {RestartButton(), RestartText()}})
        {
            AutomationProperties::SetName(control, label.Text());
        }
        ToolTipService::SetToolTip(CopyButton(), box_value(Get(std::wstring_view{L"Console_CopyTooltip"})));
        ToolTipService::SetToolTip(SaveButton(), box_value(Get(std::wstring_view{L"Console_SaveTooltip"})));
        ToolTipService::SetToolTip(AutoScrollToggle(), box_value(Get(std::wstring_view{L"Console_AutoScrollTooltip"})));

        for (auto const& list : {DriversList().as<FrameworkElement>(), ChatList().as<FrameworkElement>(), ConsoleList().as<FrameworkElement>()})
        {
            ::AcSrvApp::Ui::ChainWheelScroll(list);
        }

        m_items = single_threaded_observable_vector<IInspectable>();
        ConsoleList().ItemsSource(m_items);

        InstancePicker().SelectionChanged([this](auto&&, auto&&) {
            if (m_updatingPicker)
            {
                return;
            }
            if (auto const item = InstancePicker().SelectedItem().try_as<ComboBoxItem>())
            {
                SelectInstance(to_string(unbox_value<hstring>(item.Tag())));
            }
        });
        for (auto const& toggle : {InfoToggle(), WarningToggle(), ErrorToggle()})
        {
            toggle.Click([this](auto&&, auto&&) { Refilter(); });
        }
        AutoScrollToggle().Click([this](auto&&, auto&&) {
            if (AutoScrollToggle().IsChecked().Value() && m_items.Size() > 0)
            {
                ConsoleList().ScrollIntoView(m_items.GetAt(m_items.Size() - 1));
            }
        });
        CopyButton().Click([this](auto&&, auto&&) { OnCopy(); });
        SaveButton().Click([this](auto&&, auto&&) { OnSave(); });
        StartButton().Click([this](auto&&, auto&&) { OnStartStop(); });
        RestartButton().Click([this](auto&&, auto&&) { OnRestart(); });

        // Searching re-filters shortly after typing pauses.
        m_searchTimer = DispatcherQueue().CreateTimer();
        m_searchTimer.Interval(std::chrono::milliseconds{250});
        m_searchTimer.IsRepeating(false);
        m_searchTimer.Tick([this](auto&&, auto&&) { Refilter(); });
        SearchBox().TextChanged([this](auto&&, auto&&) {
            m_searchTimer.Stop();
            m_searchTimer.Start();
        });

        m_pollTimer = DispatcherQueue().CreateTimer();
        m_pollTimer.Interval(std::chrono::milliseconds{250});
        m_pollTimer.Tick([this](auto&&, auto&&) {
            PollConsole();
            PollLive();
        });

        LiveHeaderText().Text(Get(std::wstring_view{L"Live_Header"}));
        DriversLabel().Text(Get(std::wstring_view{L"Live_Drivers"}));
        ChatLabel().Text(Get(std::wstring_view{L"Live_Chat"}));
        ChatBox().PlaceholderText(Get(std::wstring_view{L"Live_ChatPlaceholder"}));
        SendChatButton().Content(box_value(Get(std::wstring_view{L"Live_Send"})));
        NextSessionButton().Content(box_value(Get(std::wstring_view{L"Live_NextSession"})));
        RestartSessionButton().Content(box_value(Get(std::wstring_view{L"Live_RestartSession"})));
        AutomationProperties::SetName(ChatBox(), Get(std::wstring_view{L"Live_ChatPlaceholder"}));
        AutomationProperties::SetName(DriversList(), Get(std::wstring_view{L"Live_Drivers"}));
        AutomationProperties::SetName(ChatList(), Get(std::wstring_view{L"Live_Chat"}));
        SendChatButton().Click([this](auto&&, auto&&) { OnSendChat(); });
        ChatBox().KeyDown([this](auto&&, Input::KeyRoutedEventArgs const& args) {
            if (args.Key() == Windows::System::VirtualKey::Enter)
            {
                OnSendChat();
                args.Handled(true);
            }
        });
        NextSessionButton().Click([this](auto&&, auto&&) { ServerRuntimeService::Current().NextSession(m_presetId); });
        RestartSessionButton().Click([this](auto&&, auto&&) { ServerRuntimeService::Current().RestartSession(m_presetId); });

        Loaded([this](auto&&, auto&&) {
            m_runtimeToken = ServerRuntimeService::Current().Changed([this] {
                RebuildPicker();
                UpdateStatus();
                PollConsole();
            });
            m_presetSubscription = PresetSession::Current().Subscribe([this](PresetChange change) {
                if (::AcSrvApp::HasFlag(change, PresetChange::List))
                {
                    RebuildPicker();
                }
            });
            RebuildPicker();
            SelectInstance(PresetSession::Current().ActiveId());
            m_pollTimer.Start();
        });
        Unloaded([this](auto&&, auto&&) {
            m_pollTimer.Stop();
            m_searchTimer.Stop();
            ServerRuntimeService::Current().Changed(m_runtimeToken);
            PresetSession::Current().Unsubscribe(m_presetSubscription);
        });
    }

    void LiveMonitorPage::RebuildPicker()
    {
        auto const& presets = PresetSession::Current().Presets();
        if (m_presetId.empty() || std::ranges::find(presets, m_presetId, &ac_srv::core::PresetSummary::id) == presets.end())
        {
            m_presetId = PresetSession::Current().ActiveId();
        }
        // Runtime changes arrive with every log line; only touch the picker when it would differ.
        std::wstring signature = to_hstring(m_presetId).c_str();
        for (auto const& preset : presets)
        {
            signature += L'\n' + std::wstring{to_hstring(preset.name)} + (ServerRuntimeService::Current().IsRunning(preset.id) ? L"*" : L"");
        }
        if (signature == m_pickerSignature && InstancePicker().Items().Size() == presets.size())
        {
            return;
        }
        m_pickerSignature = std::move(signature);
        m_updatingPicker = true;
        auto items = InstancePicker().Items();
        items.Clear();
        for (auto const& preset : presets)
        {
            ComboBoxItem item;
            auto const running = ServerRuntimeService::Current().IsRunning(preset.id);
            item.Content(box_value(running ? Format(L"Console_RunningPreset", to_hstring(preset.name)) : to_hstring(preset.name)));
            item.Tag(box_value(to_hstring(preset.id)));
            items.Append(item);
            if (preset.id == m_presetId)
            {
                InstancePicker().SelectedItem(item);
            }
        }
        m_updatingPicker = false;
    }

    void LiveMonitorPage::SelectInstance(std::string const& presetId)
    {
        if (presetId.empty())
        {
            return;
        }
        auto console = ServerRuntimeService::Current().Console(presetId);
        if (presetId == m_presetId && console == m_console)
        {
            UpdateStatus();
            return;
        }
        m_presetId = presetId;
        m_liveRenderedFor.clear();
        m_console = std::move(console);
        RebuildPicker();
        UpdateStatus();
        Refilter();
    }

    void LiveMonitorPage::UpdateStatus()
    {
        auto& runtime = ServerRuntimeService::Current();
        auto const state = runtime.State(m_presetId);
        auto const running = state.status == ac_srv::core::InstanceStatus::Running;
        auto const busy = runtime.IsBusy(m_presetId);

        StatusDot().Fill(::AcSrvApp::RuntimeUi::StatusBrush(m_presetId));
        StatusText().Text(::AcSrvApp::RuntimeUi::StatusText(m_presetId));
        StartText().Text(Get(std::wstring_view{running ? L"Runtime_Stop" : L"Runtime_Start"}));
        StartIcon().Glyph(running ? L"\uE71A" : L"\uE768"); // Stop / Play
        Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(StartButton(), StartText().Text());
        StartButton().IsEnabled(!busy);
        RestartButton().IsEnabled(!busy && running);

        std::wstring details;
        if (state.status == ac_srv::core::InstanceStatus::Error && !state.error.empty())
        {
            details = to_hstring(state.error);
        }
        else if (!state.stage.empty())
        {
            details = Format(L"Console_StageFolder", hstring{state.stage.wstring()});
        }
        ToolTipService::SetToolTip(StatusText(), details.empty() ? nullptr : box_value(hstring{details}));
        UpdateFooter();
        PollLive();
    }

    ac_srv::core::ConsoleFilter LiveMonitorPage::CurrentFilter()
    {
        ac_srv::core::ConsoleFilter filter;
        filter.search = to_string(SearchBox().Text());
        filter.info = InfoToggle().IsChecked().Value();
        filter.warnings = WarningToggle().IsChecked().Value();
        filter.errors = ErrorToggle().IsChecked().Value();
        return filter;
    }

    void LiveMonitorPage::Refilter()
    {
        m_shown.clear();
        m_lastSequence = 0;
        std::vector<Windows::Foundation::IInspectable> items;
        if (m_console)
        {
            auto const filter = CurrentFilter();
            auto lines = m_console->lines_after(0);
            m_lastSequence = lines.empty() ? m_console->last_sequence() : lines.back().sequence;
            for (auto& line : lines)
            {
                if (filter.matches(line))
                {
                    items.push_back(MakeItem(line));
                    m_shown.push_back(std::move(line));
                }
            }
        }
        m_items.ReplaceAll(items);
        if (AutoScrollToggle().IsChecked().Value() && m_items.Size() > 0)
        {
            ConsoleList().ScrollIntoView(m_items.GetAt(m_items.Size() - 1));
        }
        UpdateFooter();
    }

    void LiveMonitorPage::PollConsole()
    {
        if (!m_console || m_console->last_sequence() == m_lastSequence)
        {
            return;
        }
        Append(m_console->lines_after(m_lastSequence));
    }

    void LiveMonitorPage::Append(std::vector<ConsoleLine> const& lines)
    {
        if (lines.empty())
        {
            return;
        }
        m_lastSequence = lines.back().sequence;
        if (m_shown.size() > m_console->capacity() + kTrimSlack)
        {
            Refilter(); // drops what the Console Stream no longer holds
            return;
        }
        auto const filter = CurrentFilter();
        bool added = false;
        for (auto const& line : lines)
        {
            if (filter.matches(line))
            {
                m_items.Append(MakeItem(line));
                m_shown.push_back(line);
                added = true;
            }
        }
        if (added && AutoScrollToggle().IsChecked().Value())
        {
            ConsoleList().ScrollIntoView(m_items.GetAt(m_items.Size() - 1));
        }
        UpdateFooter();
    }

    void LiveMonitorPage::UpdateFooter()
    {
        // Lines leave the Console Stream only when it is full, so it holds min(lines seen, capacity).
        auto const total = m_console ? static_cast<std::size_t>(std::min<std::uint64_t>(m_lastSequence, m_console->capacity())) : 0;
        std::wstring text{Get(std::wstring_view{L"Console_Footer"})};
        auto replace = [&](std::wstring_view token, std::size_t value) {
            if (auto const pos = text.find(token); pos != std::wstring::npos)
            {
                text.replace(pos, token.size(), std::to_wstring(value));
            }
        };
        replace(L"{0}", m_shown.size());
        replace(L"{1}", total);
        FooterText().Text(text);
        EmptyText().Text(Get(std::wstring_view{total == 0 ? L"Console_Empty" : L"Console_NoMatches"}));
        EmptyText().Visibility(m_shown.empty() ? Visibility::Visible : Visibility::Collapsed);
        CopyButton().IsEnabled(!m_shown.empty());
        SaveButton().IsEnabled(!m_shown.empty());
    }

    std::vector<ConsoleLine> LiveMonitorPage::SelectedOrShownLines()
    {
        std::vector<ConsoleLine> lines;
        for (auto const& range : ConsoleList().SelectedRanges())
        {
            for (auto i = range.FirstIndex(); i <= range.LastIndex(); ++i)
            {
                if (i >= 0 && static_cast<std::size_t>(i) < m_shown.size())
                {
                    lines.push_back(m_shown[static_cast<std::size_t>(i)]);
                }
            }
        }
        if (lines.empty())
        {
            return m_shown;
        }
        std::ranges::sort(lines, {}, &ConsoleLine::sequence);
        return lines;
    }

    void LiveMonitorPage::OnCopy()
    {
        auto const text = ac_srv::core::export_console_text(SelectedOrShownLines());
        Windows::ApplicationModel::DataTransfer::DataPackage package;
        package.SetText(to_hstring(text));
        Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
    }

    fire_and_forget LiveMonitorPage::OnSave()
    {
        auto lifetime = get_strong();
        auto const& presets = PresetSession::Current().Presets();
        auto const it = std::ranges::find(presets, m_presetId, &ac_srv::core::PresetSummary::id);
        std::wstring name = it == presets.end() ? L"console" : std::wstring{to_hstring(it->name)};
        for (auto& c : name)
        {
            if (c < 32 || std::wstring_view{L"<>:\"/\\|?*"}.find(c) != std::wstring_view::npos)
            {
                c = L'_';
            }
        }
        auto const file = ::AcSrvApp::FilePickers::PickSaveFile(XamlRoot(), Get(std::wstring_view{L"Console_SaveTitle"}),
                                                                {{L"Log", L"*.log"}, {L"Text", L"*.txt"}}, name + L".log", L"log");
        if (!file)
        {
            co_return;
        }
        auto const text = ac_srv::core::export_console_text(m_shown);
        std::ofstream out{*file, std::ios::binary | std::ios::trunc};
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.close();
        if (!out)
        {
            co_await ::AcSrvApp::Dialogs::ShowError(XamlRoot(), Format(L"Console_SaveFailed", hstring{file->wstring()}));
        }
    }

    fire_and_forget LiveMonitorPage::OnStartStop()
    {
        auto lifetime = get_strong();
        auto& runtime = ServerRuntimeService::Current();
        if (runtime.IsRunning(m_presetId))
        {
            co_await runtime.StopAsync(m_presetId);
        }
        else
        {
            co_await runtime.StartAsync(XamlRoot(), m_presetId);
        }
    }

    fire_and_forget LiveMonitorPage::OnRestart()
    {
        auto lifetime = get_strong();
        co_await ServerRuntimeService::Current().RestartAsync(XamlRoot(), m_presetId);
    }

    namespace
    {
        std::wstring Clock(std::int64_t ms)
        {
            if (ms < 0) ms = 0;
            auto const total = ms / 1000;
            wchar_t buffer[32];
            swprintf_s(buffer, L"%lld:%02lld", static_cast<long long>(total / 60), static_cast<long long>(total % 60));
            return buffer;
        }

        std::wstring LapTime(std::uint32_t ms)
        {
            wchar_t buffer[32];
            swprintf_s(buffer, L"%u:%02u.%03u", ms / 60000, (ms / 1000) % 60, ms % 1000);
            return buffer;
        }

        TextBlock Cell(std::wstring const& text, double width = 0, bool secondary = false)
        {
            TextBlock block;
            block.Text(text);
            block.VerticalAlignment(VerticalAlignment::Center);
            block.TextTrimming(TextTrimming::CharacterEllipsis);
            if (width > 0)
            {
                block.Width(width);
            }
            if (secondary)
            {
                block.Foreground(Lookup(L"TextFillColorSecondaryBrush"));
            }
            return block;
        }
    }

    void LiveMonitorPage::PollLive()
    {
        RenderLive(ServerRuntimeService::Current().Live(m_presetId));
    }

    void LiveMonitorPage::RenderLive(std::optional<ac_srv::core::LiveSnapshot> const& live)
    {
        bool const running = live.has_value();
        NextSessionButton().IsEnabled(running);
        RestartSessionButton().IsEnabled(running);
        ChatBox().IsEnabled(running);
        SendChatButton().IsEnabled(running);

        if (!running)
        {
            LiveSummaryText().Text(L"");
            HealthText().Text(L"");
            DriversLabel().Text(Get(std::wstring_view{L"Live_Drivers"}));
            if (m_liveRenderedFor != "stopped")
            {
                m_liveRenderedFor = "stopped";
                DriversList().Items().Clear();
                ChatList().Items().Clear();
                auto empty = Cell(std::wstring{Get(std::wstring_view{L"Live_NoServer"})}, 0, true);
                empty.TextWrapping(TextWrapping::WrapWholeWords);
                DriversList().Items().Append(empty);
            }
            return;
        }

        // Summary line: session, timer, drivers and HTTP INFO health.
        std::wstring summary;
        auto const& s = live->session;
        if (s.known)
        {
            summary = std::wstring{to_hstring(s.name)} + L" - " + std::wstring{to_hstring(s.track)} + L" - " + Clock(s.elapsed_ms);
            if (s.time_minutes > 0)
            {
                summary += L" / " + std::to_wstring(s.time_minutes) + L" min";
            }
            else if (s.laps > 0)
            {
                summary += L" / " + std::to_wstring(s.laps) + L" " + std::wstring{Get(std::wstring_view{L"Live_Laps"})};
            }
        }
        else
        {
            summary = std::wstring{Get(std::wstring_view{L"Live_WaitingUdp"})};
        }
        if (live->info && live->info->time_left_s >= 0 && !s.known)
        {
            summary += L" - " + Clock(static_cast<std::int64_t>(live->info->time_left_s) * 1000);
        }
        LiveSummaryText().Text(summary);
        const wchar_t* health = live->health == ac_srv::core::ServerHealth::Healthy       ? L"Live_HealthHealthy"
                                : live->health == ac_srv::core::ServerHealth::Unreachable ? L"Live_HealthUnreachable"
                                                                                          : L"Live_HealthUnknown";
        HealthText().Text(Get(std::wstring_view{health}));
        DriversLabel().Text(Format(L"Live_Drivers_Count", to_hstring(static_cast<int>(live->drivers.size()))));

        // The telemetry version moves on every UDP event; only rebuild a list when what it
        // shows has changed, so the rows (and their scroll position) do not flicker.
        if (m_liveRenderedFor != m_presetId)
        {
            m_liveRenderedFor = m_presetId;
            m_driversSignature.clear();
            m_chatSignature.clear();
        }

        std::wstring driversSignature = L"d";
        for (auto const& d : live->drivers)
        {
            driversSignature += std::to_wstring(d.car_id) + L'|' + std::wstring{to_hstring(d.name)} + L'|' + std::wstring{to_hstring(d.car_model)} + L'|' +
                                std::to_wstring(d.laps) + L'|' + std::to_wstring(d.best_lap_ms.value_or(0)) + L'|' +
                                std::to_wstring(d.last_lap_ms.value_or(0)) + L';';
        }
        std::wstring chatSignature = L"c";
        for (auto const& line : live->chat)
        {
            chatSignature += std::to_wstring(line.car_id.value_or(-1)) + L'|' + std::wstring{to_hstring(line.author)} + L'|' + std::wstring{to_hstring(line.text)} + L';';
        }

        if (driversSignature != m_driversSignature)
        {
        m_driversSignature = std::move(driversSignature);
        auto drivers = DriversList().Items();
        drivers.Clear();
        if (live->drivers.empty())
        {
            drivers.Append(Cell(std::wstring{Get(std::wstring_view{L"Live_NoDrivers"})}, 0, true));
        }
        for (auto const& d : live->drivers)
        {
            Grid row;
            row.ColumnSpacing(8);
            for (double width : {170.0, 130.0, 90.0, 90.0})
            {
                ColumnDefinition column;
                column.Width(GridLengthHelper::FromPixels(width));
                row.ColumnDefinitions().Append(column);
            }
            for (int i = 0; i < 2; ++i)
            {
                ColumnDefinition column;
                column.Width(GridLengthHelper::Auto());
                row.ColumnDefinitions().Append(column);
            }
            std::wstring lap = d.best_lap_ms ? LapTime(*d.best_lap_ms) : L"-";
            std::wstring last = d.last_lap_ms ? LapTime(*d.last_lap_ms) : L"-";
            std::wstring const labelLaps{Get(std::wstring_view{L"Live_Laps"})};
            std::wstring const labelBest{Get(std::wstring_view{L"Live_Best"})};
            std::wstring const labelLast{Get(std::wstring_view{L"Live_Last"})};
            std::vector<TextBlock> cells{Cell(std::wstring{to_hstring(d.name)}, 170), Cell(std::wstring{to_hstring(d.car_model)}, 130, true),
                                         Cell(std::to_wstring(d.laps) + L" " + labelLaps, 90),
                                         Cell(labelBest + L" " + lap + L" / " + labelLast + L" " + last, 90, true)};
            cells[3].TextWrapping(TextWrapping::NoWrap);
            ToolTipService::SetToolTip(cells[3], box_value(hstring{labelBest + L" " + lap + L"\n" + labelLast + L" " + last}));
            for (int i = 0; i < 4; ++i)
            {
                Grid::SetColumn(cells[static_cast<std::size_t>(i)], i);
                row.Children().Append(cells[static_cast<std::size_t>(i)]);
            }
            Button kick;
            kick.Content(box_value(Get(std::wstring_view{L"Live_Kick"})));
            kick.Click([this, id = d.car_id](auto&&, auto&&) { ServerRuntimeService::Current().Kick(m_presetId, id); });
            Grid::SetColumn(kick, 4);
            row.Children().Append(kick);
            Button ban;
            ban.Content(box_value(Get(std::wstring_view{L"Live_Ban"})));
            ban.Click([this, id = d.car_id, name = d.name](auto&&, auto&&) { OnBan(id, name); });
            Grid::SetColumn(ban, 5);
            row.Children().Append(ban);
            drivers.Append(row);
        }
        }

        if (chatSignature == m_chatSignature)
        {
            return;
        }
        m_chatSignature = std::move(chatSignature);
        auto chat = ChatList().Items();
        chat.Clear();
        if (live->chat.empty())
        {
            chat.Append(Cell(std::wstring{Get(std::wstring_view{L"Live_NoChat"})}, 0, true));
        }
        for (auto const& line : live->chat)
        {
            auto const author = line.car_id ? std::wstring{to_hstring(line.author)} : std::wstring{Get(std::wstring_view{L"Live_Server"})};
            auto block = Cell(author + L": " + std::wstring{to_hstring(line.text)});
            block.TextWrapping(TextWrapping::WrapWholeWords);
            chat.Append(block);
        }
        if (!live->chat.empty() && chat.Size() > 0)
        {
            ChatList().ScrollIntoView(chat.GetAt(chat.Size() - 1));
        }
    }

    void LiveMonitorPage::OnSendChat()
    {
        auto const text = to_string(ChatBox().Text());
        if (text.empty())
        {
            return;
        }
        if (ServerRuntimeService::Current().BroadcastChat(m_presetId, text))
        {
            ChatBox().Text(L"");
        }
    }

    fire_and_forget LiveMonitorPage::OnBan(int carId, std::string name)
    {
        auto lifetime = get_strong();
        auto const confirmed = co_await ::AcSrvApp::Dialogs::Confirm(
            XamlRoot(), Format(L"Live_BanTitle", to_hstring(name)), Get(std::wstring_view{L"Live_BanMessage"}),
            Get(std::wstring_view{L"Live_Ban"}));
        if (!confirmed)
        {
            co_return;
        }
        if (!ServerRuntimeService::Current().Ban(m_presetId, carId))
        {
            co_await ::AcSrvApp::Dialogs::ShowError(XamlRoot(), Get(std::wstring_view{L"Live_BanNoGuid"}));
        }
    }
}
