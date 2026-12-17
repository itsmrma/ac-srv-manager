#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "SectionPage.xaml.h"
#include "SettingsPage.xaml.h"
#include "Strings.h"

#include <ac_srv/core/product.hpp>
#include <ac_srv/core/shell_sections.hpp>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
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
}

namespace winrt::AcSrvApp::implementation
{
    MainWindow::MainWindow()
    {
        InitializeComponent();

        ConfigureTitleBar();
        ApplyBackdrop();
        BuildNavigation();
        InitializeLibrary();

        AppWindow().Resize({1280, 820});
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
            ContentFrame().Navigate(xaml_typename<AcSrvApp::SectionPage>(),
                                    box_value(::AcSrvApp::Strings::Get(section->title_resource_key)));
        }
    }
}
