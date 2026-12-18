#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "CspPage.xaml.h"
#include "DashboardPage.xaml.h"
#include "LiveMonitorPage.xaml.h"
#include "EntryListPage.xaml.h"
#include "PresetSession.h"
#include "RawIniPage.xaml.h"
#include "ServerPage.xaml.h"
#include "SettingsPage.xaml.h"
#include "Strings.h"
#include "TrackCarsPage.xaml.h"

#include <ac_srv/core/product.hpp>
#include <ac_srv/core/shell_sections.hpp>

#include "RealismRulesPage.xaml.h"
#include "SessionSchedulePage.xaml.h"
#include "WeatherGripPage.xaml.h"

#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Windows.System.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using Windows::Foundation::IInspectable;
namespace Backdrops = Microsoft::UI::Composition::SystemBackdrops;

namespace
{
    using ac_srv::core::ShellSection;

    // Segoe Fluent Icons glyph for each workspace section (presentation concern).
    wchar_t const* GlyphFor(ShellSection section)
    {
        switch (section)
        {
        case ShellSection::Dashboard: return L"\uE80F";     // Home
        case ShellSection::Server: return L"\uE968";        // Network
        case ShellSection::TrackAndCars: return L"\uE804";  // Car
        case ShellSection::EntryList: return L"\uE8FD";     // BulletedList
        case ShellSection::Sessions: return L"\uE787";      // Calendar
        case ShellSection::Conditions: return L"\uE9CA";    // Weather / Cloud
        case ShellSection::Rules: return L"\uE8D7";         // Permissions
        case ShellSection::CspExtensions: return L"\uEA86"; // Puzzle
        case ShellSection::RawIniDiff: return L"\uE943";    // Code
        case ShellSection::LiveMonitor: return L"\uE9D9";   // Diagnostic
        }
        return L"\uE7C3";
    }

    bool IsWithin(DependencyObject node, DependencyObject const& ancestor)
    {
        while (node)
        {
            if (node == ancestor) return true;
            node = Media::VisualTreeHelper::GetParent(node);
        }
        return false;
    }

    // The focused text field inside the workspace, or null. For a NumberBox this is the
    // NumberBox itself, so its spin buttons count as part of the field.
    DependencyObject FocusedTextField(XamlRoot const& root, Frame const& workspace)
    {
        auto const focused = Input::FocusManager::GetFocusedElement(root).try_as<DependencyObject>();
        if (!focused || !focused.try_as<TextBox>() || !IsWithin(focused, workspace)) return nullptr;
        for (auto node = focused; node; node = Media::VisualTreeHelper::GetParent(node))
        {
            if (node.try_as<NumberBox>()) return node;
        }
        return focused;
    }

    // A text field keeps keyboard focus until the user picks another control, so clicking
    // empty space or pressing Esc releases it (a NumberBox commits its value on the way out).
    void InstallFocusRelease(FrameworkElement const& root, Frame const& workspace)
    {
        auto release = [workspace] {
            workspace.IsTabStop(true);
            workspace.UseSystemFocusVisuals(false);
            workspace.Focus(FocusState::Programmatic);
        };
        root.AddHandler(UIElement::PointerPressedEvent(),
                        box_value(Input::PointerEventHandler{[root, workspace, release](IInspectable const&, Input::PointerRoutedEventArgs const& args) {
                            auto const field = FocusedTextField(root.XamlRoot(), workspace);
                            auto const source = args.OriginalSource().try_as<DependencyObject>();
                            if (field && !(source && IsWithin(source, field))) release();
                        }}),
                        true);
        root.AddHandler(UIElement::KeyDownEvent(),
                        box_value(Input::KeyEventHandler{[root, workspace, release](IInspectable const&, Input::KeyRoutedEventArgs const& args) {
                            if (args.Key() == Windows::System::VirtualKey::Escape && FocusedTextField(root.XamlRoot(), workspace))
                            {
                                release();
                                args.Handled(true);
                            }
                        }}),
                        false);
    }
}

namespace winrt::AcSrvApp::implementation
{
    MainWindow::MainWindow()
    {
        InitializeComponent();

        InitializePresets();
        ConfigureTitleBar();
        ApplyBackdrop();
        BuildNavigation();
        InitializeLibrary();
        InitializeRuntime();
        InitializePreflight();
        InstallFocusRelease(RootGrid(), ContentFrame());

        AppWindow().Resize({1280, 820});
    }

    void MainWindow::InitializePresets()
    {
        ::AcSrvApp::PresetSession::Current().Initialize(::AcSrvApp::Strings::Get(std::wstring_view{L"Preset_DefaultName"}));

        // Pending Draft State edits are written before the window goes away.
        Closed([](auto&&, auto&&) {
            try
            {
                ::AcSrvApp::PresetSession::Current().FlushDraft();
            }
            catch (...)
            {
            }
        });

        ActivePresetBar().SizeChanged([this](auto&&, auto&&) { UpdateTitleBarPassthrough(); });
        AppTitleBar().SizeChanged([this](auto&&, auto&&) { UpdateTitleBarPassthrough(); });
    }

    // The extended title bar is a drag region; let pointer input reach the interactive
    // title-bar content (preset switcher, Library Refresh).
    void MainWindow::UpdateTitleBarPassthrough()
    {
        if (!AppTitleBar().XamlRoot())
        {
            return;
        }
        auto const scale = AppTitleBar().XamlRoot().RasterizationScale();

        // Keep the Library Refresh control clear of the system caption buttons.
        LibraryRefresh().Margin(ThicknessHelper::FromLengths(0, 0, AppWindow().TitleBar().RightInset() / scale + 8, 0));

        std::vector<Windows::Graphics::RectInt32> rects;
        for (FrameworkElement const element :
             {ActivePresetBar().as<FrameworkElement>(), ServerControls().as<FrameworkElement>(), PreflightButton().as<FrameworkElement>(),
              LibraryRefresh().as<FrameworkElement>()})
        {
            if (element.ActualWidth() <= 0)
            {
                continue;
            }
            auto const bounds = element.TransformToVisual(nullptr).TransformBounds(
                {0, 0, static_cast<float>(element.ActualWidth()), static_cast<float>(element.ActualHeight())});
            rects.push_back({
                static_cast<int32_t>(bounds.X * scale),
                static_cast<int32_t>(bounds.Y * scale),
                static_cast<int32_t>(bounds.Width * scale),
                static_cast<int32_t>(bounds.Height * scale),
            });
        }
        Microsoft::UI::Input::InputNonClientPointerSource::GetForWindowId(AppWindow().Id())
            .SetRegionRects(Microsoft::UI::Input::NonClientRegionKind::Passthrough, rects);
    }

    void MainWindow::ConfigureTitleBar()
    {
        auto const title = ::AcSrvApp::Strings::Get(std::wstring_view{L"AppDisplayName"});
        Title(title);
        AppTitleText().Text(title);

        ExtendsContentIntoTitleBar(true);
        SetTitleBar(AppTitleBar());
        AppWindow().TitleBar().PreferredHeightOption(Microsoft::UI::Windowing::TitleBarHeightOption::Tall);
    }

    // Mica on Windows 11, Desktop Acrylic where Mica is unavailable (Windows 10),
    // otherwise a solid theme brush.
    void MainWindow::ApplyBackdrop()
    {
        if (Backdrops::MicaController::IsSupported())
        {
            SystemBackdrop(Media::MicaBackdrop{});
            m_backdropName = ::AcSrvApp::Strings::Get(std::wstring_view{L"Backdrop_Mica"});
        }
        else if (Backdrops::DesktopAcrylicController::IsSupported())
        {
            SystemBackdrop(Media::DesktopAcrylicBackdrop{});
            m_backdropName = ::AcSrvApp::Strings::Get(std::wstring_view{L"Backdrop_Acrylic"});
        }
        else
        {
            auto const brush = Application::Current().Resources().Lookup(box_value(L"ApplicationPageBackgroundThemeBrush"));
            RootGrid().Background(brush.as<Media::Brush>());
            m_backdropName = ::AcSrvApp::Strings::Get(std::wstring_view{L"Backdrop_Solid"});
        }
    }

    void MainWindow::BuildNavigation()
    {
        auto items = NavView().MenuItems();
        for (auto const& section : ac_srv::core::shell_sections())
        {
            NavigationViewItem item;
            item.Content(box_value(::AcSrvApp::Strings::Get(section.title_resource_key)));
            item.Tag(box_value(to_hstring(section.tag)));
            FontIcon icon;
            icon.Glyph(GlyphFor(section.id));
            item.Icon(icon);
            items.Append(item);
        }

        NavView().SelectionChanged({this, &MainWindow::OnNavSelectionChanged});
        NavView().Loaded([this](auto&&, auto&&) {
            if (auto settings = NavView().SettingsItem().try_as<NavigationViewItem>())
            {
                settings.Content(box_value(::AcSrvApp::Strings::Get(std::wstring_view{L"Nav_Settings"})));
            }
        });

        NavView().SelectedItem(items.GetAt(0));
    }

    void MainWindow::OnNavSelectionChanged(NavigationView const&, NavigationViewSelectionChangedEventArgs const& args)
    {
        if (args.IsSettingsSelected())
        {
            ContentFrame().Navigate(xaml_typename<AcSrvApp::SettingsPage>(), box_value(m_backdropName));
            return;
        }

        auto const item = args.SelectedItem().try_as<NavigationViewItem>();
        if (!item)
        {
            return;
        }
        auto const tag = to_string(unbox_value<hstring>(item.Tag()));
        if (auto const* section = ac_srv::core::find_shell_section(tag))
        {
            switch (section->id)
            {
            case ShellSection::Dashboard: ContentFrame().Navigate(xaml_typename<AcSrvApp::DashboardPage>()); return;
            case ShellSection::Server: ContentFrame().Navigate(xaml_typename<AcSrvApp::ServerPage>()); return;
            case ShellSection::TrackAndCars: ContentFrame().Navigate(xaml_typename<AcSrvApp::TrackCarsPage>()); return;
            case ShellSection::EntryList: ContentFrame().Navigate(xaml_typename<AcSrvApp::EntryListPage>()); return;
            case ShellSection::Sessions: ContentFrame().Navigate(xaml_typename<AcSrvApp::SessionSchedulePage>()); return;
            case ShellSection::Conditions: ContentFrame().Navigate(xaml_typename<AcSrvApp::WeatherGripPage>()); return;
            case ShellSection::Rules: ContentFrame().Navigate(xaml_typename<AcSrvApp::RealismRulesPage>()); return;
            case ShellSection::CspExtensions: ContentFrame().Navigate(xaml_typename<AcSrvApp::CspPage>()); return;
            case ShellSection::RawIniDiff: ContentFrame().Navigate(xaml_typename<AcSrvApp::RawIniPage>()); return;
            case ShellSection::LiveMonitor: ContentFrame().Navigate(xaml_typename<AcSrvApp::LiveMonitorPage>()); return;
            }
        }
    }
}
