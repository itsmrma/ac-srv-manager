#include "pch.h"
#include "PreflightUi.h"

#include "LibraryService.h"
#include "PresetSession.h"
#include "ServerRuntimeService.h"
#include "Strings.h"

#include <ac_srv/core/shell_sections.hpp>

#include <winrt/Microsoft.UI.Xaml.Automation.h>

#include <algorithm>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ac_srv::core::PreflightIssue;
using ac_srv::core::PreflightReport;
using ac_srv::core::PreflightSeverity;
using ::AcSrvApp::Strings::Get;

namespace AcSrvApp::PreflightUi
{
    namespace
    {
        Style Lookup(wchar_t const* key)
        {
            return Application::Current().Resources().Lookup(box_value(key)).as<Style>();
        }

        Media::Brush Brush(wchar_t const* key)
        {
            return Application::Current().Resources().Lookup(box_value(key)).as<Media::Brush>();
        }

        hstring SectionTitle(ac_srv::core::ShellSection section)
        {
            auto const sections = ac_srv::core::shell_sections();
            auto const it = std::ranges::find(sections, section, &ac_srv::core::ShellSectionInfo::id);
            return it == sections.end() ? hstring{} : Get(it->title_resource_key);
        }
    }

    PreflightReport Run(ac_srv::core::PresetConfig const& config, std::string const& presetId, ac_srv::core::PreflightTarget target)
    {
        auto const& library = LibraryService::Current();
        auto const cars = library.Library().cars();
        auto const tracks = library.Library().tracks();

        auto& session = PresetSession::Current();
        std::vector<ac_srv::core::PeerPreset> peers;
        for (auto const& preset : session.Presets())
        {
            if (preset.id == presetId)
            {
                continue;
            }
            try
            {
                peers.push_back({preset.id, preset.name, session.WorkingOf(preset.id).server_cfg,
                                 ServerRuntimeService::Current().IsRunning(preset.id)});
            }
            catch (std::exception const&)
            {
                // A preset that cannot be read has no ports to compare.
            }
        }

        ac_srv::core::PreflightContext context;
        context.target = target;
        context.game_root = library.GameRoot();
        context.cars = cars;
        context.tracks = tracks;
        context.peers = peers;
        // A running preset holds its own ports; probing them would only find itself.
        if (!ServerRuntimeService::Current().IsRunning(presetId))
        {
            context.port_in_use = ac_srv::core::is_os_port_in_use;
        }
        return ac_srv::core::run_preflight(config, context);
    }

    hstring Message(PreflightIssue const& issue)
    {
        std::wstring text{Get(ac_srv::core::preflight_message_key(issue.rule))};
        for (std::size_t i = 0; i < issue.args.size(); ++i)
        {
            auto const token = L"{" + std::to_wstring(i) + L"}";
            auto const value = std::wstring{to_hstring(issue.args[i])};
            for (auto pos = text.find(token); pos != std::wstring::npos; pos = text.find(token, pos + value.size()))
            {
                text.replace(pos, token.size(), value);
            }
        }
        return hstring{text};
    }

    hstring Summary(PreflightReport const& report)
    {
        if (report.issues.empty())
        {
            return Get(std::wstring_view{L"Preflight_NoIssues"});
        }
        std::wstring text{Get(std::wstring_view{L"Preflight_Summary"})};
        auto replace = [&](std::wstring_view token, std::size_t count) {
            if (auto const pos = text.find(token); pos != std::wstring::npos)
            {
                text.replace(pos, token.size(), std::to_wstring(count));
            }
        };
        replace(L"{0}", report.errors());
        replace(L"{1}", report.warnings());
        return hstring{text};
    }

    UIElement IssueRow(PreflightIssue const& issue)
    {
        Grid row;
        row.ColumnSpacing(12);
        row.Padding(ThicknessHelper::FromLengths(0, 8, 0, 8));
        ColumnDefinition iconColumn;
        iconColumn.Width(GridLengthHelper::Auto());
        row.ColumnDefinitions().Append(iconColumn);
        row.ColumnDefinitions().Append(ColumnDefinition{});

        bool const error = issue.severity == PreflightSeverity::Error;
        FontIcon icon;
        icon.Glyph(error ? L"\uEA39" : L"\uE7BA"); // ErrorBadge / Warning
        icon.FontSize(16);
        icon.VerticalAlignment(VerticalAlignment::Top);
        icon.Margin(ThicknessHelper::FromLengths(0, 2, 0, 0));
        icon.Foreground(Brush(error ? L"SystemFillColorCriticalBrush" : L"SystemFillColorCautionBrush"));
        Automation::AutomationProperties::SetName(icon, Get(std::wstring_view{error ? L"Preflight_Error" : L"Preflight_Warning"}));
        row.Children().Append(icon);

        StackPanel text;
        Grid::SetColumn(text, 1);
        TextBlock message;
        message.Text(Message(issue));
        message.TextWrapping(TextWrapping::Wrap);
        message.Style(Lookup(L"BodyTextBlockStyle"));
        text.Children().Append(message);
        TextBlock section;
        section.Text(SectionTitle(issue.section));
        section.Style(Lookup(L"CaptionTextBlockStyle"));
        section.Foreground(Brush(L"TextFillColorSecondaryBrush"));
        text.Children().Append(section);
        row.Children().Append(text);

        Automation::AutomationProperties::SetName(row, Message(issue));
        return row;
    }

    UIElement IssueList(PreflightReport const& report)
    {
        StackPanel list;
        for (auto const& issue : report.issues)
        {
            list.Children().Append(IssueRow(issue));
        }
        ScrollViewer scroller;
        scroller.MaxHeight(360);
        scroller.Content(list);
        return scroller;
    }
}
