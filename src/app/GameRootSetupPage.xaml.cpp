#include "pch.h"
#include "GameRootSetupPage.xaml.h"
#if __has_include("GameRootSetupPage.g.cpp")
#include "GameRootSetupPage.g.cpp"
#endif

#include "LibraryService.h"
#include "LibraryUi.h"
#include "Strings.h"

#include <algorithm>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
namespace library = ac_srv::core::library;

namespace winrt::AcSrvApp::implementation
{
    GameRootSetupPage::GameRootSetupPage()
    {
        InitializeComponent();

        using ::AcSrvApp::Strings::Get;
        HeaderText().Text(Get(std::wstring_view{L"Setup_Title"}));
        IntroText().Text(Get(std::wstring_view{L"Setup_Intro"}));
        DetectedHeader().Text(Get(std::wstring_view{L"Setup_DetectedHeader"}));
        NoneDetectedText().Text(Get(std::wstring_view{L"Setup_NoneDetected"}));
        DetectAgainButton().Content(box_value(Get(std::wstring_view{L"Setup_DetectAgain"})));
        ManualHeader().Text(Get(std::wstring_view{L"Setup_ManualHeader"}));
        PathBox().PlaceholderText(Get(std::wstring_view{L"Setup_PathPlaceholder"}));
        BrowseButton().Content(box_value(Get(std::wstring_view{L"Setup_Browse"})));
        ContinueButton().Content(box_value(Get(std::wstring_view{L"Setup_Continue"})));

        Detect();
    }

    void GameRootSetupPage::Detect()
    {
        m_detected = ::AcSrvApp::LibraryService::Current().DetectGameRoots();
        DetectedList().Items().Clear();
        for (auto const& inspection : m_detected)
        {
            DetectedList().Items().Append(::AcSrvApp::LibraryUi::InstallationRow(inspection));
        }
        const bool any = !m_detected.empty();
        DetectedList().Visibility(any ? Visibility::Visible : Visibility::Collapsed);
        NoneDetectedText().Visibility(any ? Visibility::Collapsed : Visibility::Visible);

        // Preselect the first valid installation.
        const auto valid = std::ranges::find_if(m_detected, [](auto const& i) { return i.is_valid(); });
        if (valid != m_detected.end())
        {
            DetectedList().SelectedIndex(static_cast<int32_t>(valid - m_detected.begin()));
        }
    }

    void GameRootSetupPage::Validate()
    {
        using ::AcSrvApp::Strings::Get;
        const std::wstring text{PathBox().Text()};
        if (text.empty())
        {
            m_valid = false;
            ValidationBar().IsOpen(false);
            ContinueButton().IsEnabled(false);
            return;
        }

        const auto inspection = library::inspect_game_root(std::filesystem::path{text});
        m_valid = inspection.is_valid();
        ValidationBar().Severity(m_valid ? InfoBarSeverity::Success : InfoBarSeverity::Warning);
        ValidationBar().Title(Get(std::wstring_view{m_valid ? L"GameRoot_ValidTitle" : L"GameRoot_InvalidTitle"}));
        ValidationBar().Message(m_valid ? ::AcSrvApp::LibraryUi::DescribeContents(inspection) + L" \u00B7 " +
                                              ::AcSrvApp::LibraryUi::DescribeValidity(inspection)
                                        : ::AcSrvApp::LibraryUi::DescribeValidity(inspection));
        ValidationBar().IsOpen(true);
        ContinueButton().IsEnabled(m_valid);
    }

    void GameRootSetupPage::OnDetectedSelectionChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        const auto index = DetectedList().SelectedIndex();
        if (index >= 0 && static_cast<std::size_t>(index) < m_detected.size())
        {
            PathBox().Text(m_detected[static_cast<std::size_t>(index)].path.wstring());
            Validate();
        }
    }

    void GameRootSetupPage::OnDetectAgainClick(IInspectable const&, RoutedEventArgs const&)
    {
        Detect();
    }

    void GameRootSetupPage::OnPathTextChanged(IInspectable const&, TextChangedEventArgs const&)
    {
        Validate();
    }

    void GameRootSetupPage::OnBrowseClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::optional<std::filesystem::path> initial;
        if (!PathBox().Text().empty()) initial = std::filesystem::path{std::wstring{PathBox().Text()}};
        if (const auto folder = ::AcSrvApp::LibraryUi::PickFolder(XamlRoot(), initial))
        {
            DetectedList().SelectedIndex(-1);
            PathBox().Text(folder->wstring());
            Validate();
        }
    }

    void GameRootSetupPage::OnContinueClick(IInspectable const&, RoutedEventArgs const&)
    {
        Validate();
        if (!m_valid) return;
        try
        {
            ::AcSrvApp::LibraryService::Current().SelectGameRoot(std::filesystem::path{std::wstring{PathBox().Text()}});
        }
        catch (std::exception const& e)
        {
            ValidationBar().Severity(InfoBarSeverity::Error);
            ValidationBar().Title(::AcSrvApp::Strings::Get(std::wstring_view{L"GameRoot_InvalidTitle"}));
            ValidationBar().Message(::AcSrvApp::LibraryUi::Format(L"Settings_GameRootSaveFailed", {std::wstring{to_hstring(e.what())}}));
            ValidationBar().IsOpen(true);
        }
    }
}
