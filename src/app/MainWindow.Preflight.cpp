// MainWindow: Preflight Check diagnostics drawer and its title-bar toggle.
#include "pch.h"
#include "MainWindow.xaml.h"

#include "LibraryService.h"
#include "PreflightUi.h"
#include "PresetSession.h"
#include "Strings.h"

#include <ac_srv/core/shell_sections.hpp>

#include <winrt/Microsoft.UI.Xaml.Automation.h>

#include <algorithm>
#include <chrono>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::Strings::Get;

namespace winrt::AcSrvApp::implementation
{
    void MainWindow::InitializePreflight()
    {
        PreflightTitle().Text(Get(std::wstring_view{L"Preflight_Title"}));
        PreflightButtonText().Text(Get(std::wstring_view{L"Preflight_Button"}));
        PreflightHint().Text(Get(std::wstring_view{L"Preflight_Hint"}));
        auto const buttonTip = Get(std::wstring_view{L"Preflight_ButtonTooltip"});
        ToolTipService::SetToolTip(PreflightButton(), box_value(buttonTip));
        Automation::AutomationProperties::SetName(PreflightButton(), buttonTip);
        for (auto const& [button, key] : {std::pair{PreflightRerunButton(), L"Preflight_Rerun"}, std::pair{PreflightCloseButton(), L"Preflight_Close"}})
        {
            auto const text = Get(std::wstring_view{key});
            ToolTipService::SetToolTip(button, box_value(text));
            Automation::AutomationProperties::SetName(button, text);
        }

        PreflightButton().Click([this](auto&&, auto&&) {
            auto const open = !PreflightDrawer().IsPaneOpen();
            if (open)
            {
                RunPreflightNow();
            }
            PreflightDrawer().IsPaneOpen(open);
        });
        PreflightCloseButton().Click([this](auto&&, auto&&) { PreflightDrawer().IsPaneOpen(false); });
        PreflightRerunButton().Click([this](auto&&, auto&&) { RunPreflightNow(); });
        PreflightList().ItemClick([this](auto&&, ItemClickEventArgs const& args) {
            auto const tag = args.ClickedItem().try_as<FrameworkElement>();
            if (tag && tag.Tag())
            {
                NavigateToSection(to_string(unbox_value<hstring>(tag.Tag())));
                PreflightDrawer().IsPaneOpen(false);
            }
        });
        PreflightButton().SizeChanged([this](auto&&, auto&&) { UpdateTitleBarPassthrough(); });

        // Re-check shortly after edits, preset switches and Library Refreshes settle.
        m_preflightTimer = DispatcherQueue().CreateTimer();
        m_preflightTimer.Interval(std::chrono::milliseconds{500});
        m_preflightTimer.IsRepeating(false);
        m_preflightTimer.Tick([this](auto&&, auto&&) { RunPreflightNow(); });
        m_preflightSubscription = ::AcSrvApp::PresetSession::Current().Subscribe([this](::AcSrvApp::PresetChange) { SchedulePreflight(); });
        m_preflightLibraryToken = ::AcSrvApp::LibraryService::Current().Changed([this] { SchedulePreflight(); });
        Closed([this](auto&&, auto&&) {
            m_preflightTimer.Stop();
            ::AcSrvApp::PresetSession::Current().Unsubscribe(m_preflightSubscription);
            ::AcSrvApp::LibraryService::Current().Changed(m_preflightLibraryToken);
        });

        SchedulePreflight();
    }

    void MainWindow::SchedulePreflight()
    {
        m_preflightTimer.Stop();
        m_preflightTimer.Start();
    }

    void MainWindow::RunPreflightNow()
    {
        m_preflightTimer.Stop();
        auto& session = ::AcSrvApp::PresetSession::Current();
        auto& library = ::AcSrvApp::LibraryService::Current();
        auto items = PreflightList().Items();
        items.Clear();
        if (session.ActiveId().empty() || library.SetupRequired())
        {
            PreflightBadge().Visibility(Visibility::Collapsed);
            PreflightSummary().Text(L"");
            return;
        }

        ac_srv::core::PreflightReport report;
        try
        {
            report = ::AcSrvApp::PreflightUi::Run(session.Working(), session.ActiveId(), ac_srv::core::PreflightTarget::Launch);
        }
        catch (std::exception const& e)
        {
            PreflightSummary().Text(to_hstring(e.what()));
            return;
        }

        PreflightSummary().Text(::AcSrvApp::PreflightUi::Summary(report));
        auto const errors = report.errors();
        auto const warnings = report.warnings();
        if (errors + warnings == 0)
        {
            PreflightBadge().Visibility(Visibility::Collapsed);
            PreflightIcon().Glyph(L"\uE9D5"); // CheckList
        }
        else
        {
            auto const style = errors ? L"CriticalValueInfoBadgeStyle" : L"CautionValueInfoBadgeStyle";
            PreflightBadge().Style(Application::Current().Resources().Lookup(box_value(style)).as<Style>());
            PreflightBadge().Value(static_cast<int32_t>(errors ? errors : warnings));
            PreflightBadge().Visibility(Visibility::Visible);
            PreflightIcon().Glyph(errors ? L"\uEA39" : L"\uE7BA"); // ErrorBadge / Warning
        }
        Automation::AutomationProperties::SetHelpText(PreflightButton(), ::AcSrvApp::PreflightUi::Summary(report));

        auto const sections = ac_srv::core::shell_sections();
        for (auto const& issue : report.issues)
        {
            auto row = ::AcSrvApp::PreflightUi::IssueRow(issue).as<FrameworkElement>();
            auto const it = std::ranges::find(sections, issue.section, &ac_srv::core::ShellSectionInfo::id);
            if (it != sections.end())
            {
                row.Tag(box_value(to_hstring(it->tag)));
            }
            items.Append(row);
        }
    }

    void MainWindow::NavigateToSection(std::string_view tag)
    {
        for (auto const& item : NavView().MenuItems())
        {
            auto const navItem = item.try_as<NavigationViewItem>();
            if (navItem && navItem.Tag() && to_string(unbox_value<hstring>(navItem.Tag())) == tag)
            {
                NavView().SelectedItem(navItem);
                return;
            }
        }
    }
}
