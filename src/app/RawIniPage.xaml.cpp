#include "pch.h"
#include "RawIniPage.xaml.h"
#if __has_include("RawIniPage.g.cpp")
#include "RawIniPage.g.cpp"
#endif

#include "Strings.h"

#include <winrt/Microsoft.UI.Text.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Documents.h>

#include <ac_srv/core/preset_store.hpp>

#include <algorithm>
#include <array>
#include <string_view>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
using ::AcSrvApp::Strings::Get;

namespace
{
    // The files shown on this page, as named by ac_srv::core::preset_files().
    constexpr std::array kShownFiles{std::string_view{"server_cfg.ini"}, std::string_view{"entry_list.ini"},
                                     std::string_view{"csp_extra_options.ini"}};

    Media::Brush ThemeBrush(wchar_t const* key, Windows::UI::Color fallback)
    {
        if (auto const value = Application::Current().Resources().TryLookup(box_value(key)))
        {
            if (auto const brush = value.try_as<Media::Brush>())
            {
                return brush;
            }
        }
        return Media::SolidColorBrush{fallback};
    }
}

namespace winrt::AcSrvApp::implementation
{
    RawIniPage::RawIniPage()
    {
        InitializeComponent();

        HeaderText().Text(Get(std::wstring_view{L"Nav_RawIni"}));
        SubtitleText().Text(Get(std::wstring_view{L"RawIni_Subtitle"}));
        DiffHeaderText().Text(Get(std::wstring_view{L"RawIni_DiffHeader"}));
        NoChangesText().Text(Get(std::wstring_view{L"RawIni_NoChanges"}));

        auto const font = Resources().Lookup(box_value(L"RawIniFont")).as<Media::FontFamily>();
        for (auto const& file : ac_srv::core::preset_files())
        {
            if (std::ranges::find(kShownFiles, file.file_name) == kShownFiles.end())
            {
                continue;
            }
            TextBox box;
            box.AcceptsReturn(true);
            box.TextWrapping(TextWrapping::NoWrap);
            box.IsSpellCheckEnabled(false);
            box.IsTextPredictionEnabled(false);
            box.FontFamily(font);
            box.FontSize(13);
            box.VerticalAlignment(VerticalAlignment::Stretch);
            box.Margin(ThicknessHelper::FromLengths(0, 8, 0, 0));
            ScrollViewer::SetHorizontalScrollBarVisibility(box, ScrollBarVisibility::Auto);
            ScrollViewer::SetVerticalScrollBarVisibility(box, ScrollBarVisibility::Auto);
            Automation::AutomationProperties::SetName(box, to_hstring(file.file_name));

            auto const member = file.text;
            box.TextChanged([this, member, box](auto&&, auto&&) {
                if (!m_loading)
                {
                    PresetSession::Current().Edit(member, ::AcSrvApp::FromUiText(box.Text()));
                }
            });

            PivotItem item;
            item.Header(box_value(to_hstring(file.file_name)));
            item.Content(box);
            FilePivot().Items().Append(item);
            m_editors.push_back({member, box});
        }

        Loaded([this](auto&&, auto&&) {
            m_subscription = PresetSession::Current().Subscribe([this](PresetChange change) {
                if (::AcSrvApp::HasFlag(change, PresetChange::Content))
                {
                    LoadFiles();
                }
                UpdateDiff();
            });
            LoadFiles();
            UpdateDiff();
        });
        Unloaded([this](auto&&, auto&&) { PresetSession::Current().Unsubscribe(m_subscription); });
    }

    void RawIniPage::LoadFiles()
    {
        auto const& working = PresetSession::Current().Working();
        m_loading = true;
        for (auto const& editor : m_editors)
        {
            editor.box.Text(::AcSrvApp::ToUiText(working.*editor.text));
        }
        m_loading = false;
    }

    void RawIniPage::UpdateDiff()
    {
        auto const& session = PresetSession::Current();
        auto const diff = ac_srv::core::diff_preset(session.Committed(), session.Working());

        auto blocks = DiffText().Blocks();
        blocks.Clear();
        NoChangesText().Visibility(diff.empty() ? Visibility::Visible : Visibility::Collapsed);
        if (diff.empty())
        {
            return;
        }

        auto const added = ThemeBrush(L"SystemFillColorSuccessBrush", {255, 16, 124, 16});
        auto const removed = ThemeBrush(L"SystemFillColorCriticalBrush", {255, 196, 43, 28});
        auto const hunk = ThemeBrush(L"AccentTextFillColorPrimaryBrush", {255, 0, 95, 184});

        Documents::Paragraph paragraph;
        std::string_view rest{diff};
        while (!rest.empty())
        {
            auto const end = rest.find('\n');
            auto const line = rest.substr(0, end);
            rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);

            Documents::Run run;
            run.Text(to_hstring(line));
            if (line.starts_with("+++") || line.starts_with("---"))
            {
                run.FontWeight(Microsoft::UI::Text::FontWeights::SemiBold());
            }
            else if (line.starts_with("+"))
            {
                run.Foreground(added);
            }
            else if (line.starts_with("-"))
            {
                run.Foreground(removed);
            }
            else if (line.starts_with("@@"))
            {
                run.Foreground(hunk);
            }
            paragraph.Inlines().Append(run);
            if (!rest.empty())
            {
                paragraph.Inlines().Append(Documents::LineBreak{});
            }
        }
        blocks.Append(paragraph);
    }
}
