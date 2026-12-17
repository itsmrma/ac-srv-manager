#include "pch.h"
#include "CspPage.xaml.h"
#if __has_include("CspPage.g.cpp")
#include "CspPage.g.cpp"
#endif

#include "LibraryService.h"
#include "PresetSession.h"
#include "SettingsCards.h"
#include "Strings.h"

#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/config/csp_extensions.hpp>
#include <ac_srv/core/config/mod_download_links.hpp>

#include <winrt/Microsoft.UI.Xaml.Automation.h>

#include <array>
#include <cmath>
#include <map>
#include <stdexcept>
#include <utility>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
namespace Cards = ::AcSrvApp::SettingsCards;
namespace core = ac_srv::core;

namespace
{
    constexpr std::array kRuleGroups{
        std::pair{core::CspRuleGroup::Racing, L"Csp_Group_Racing"},
        std::pair{core::CspRuleGroup::PitLane, L"Csp_Group_PitLane"},
        std::pair{core::CspRuleGroup::Weather, L"Csp_Group_Weather"},
        std::pair{core::CspRuleGroup::ChatAndVisuals, L"Csp_Group_ChatAndVisuals"},
    };

    // Offered when a minimum CSP version is first required; the host can change it.
    constexpr int kSuggestedMinVersion = 2144;
    constexpr int kMaxMinVersion = 999999;

    hstring Text(std::wstring_view key)
    {
        return ::AcSrvApp::Strings::Get(key);
    }

    Media::Brush ThemeBrush(wchar_t const* key)
    {
        return Application::Current().Resources().Lookup(box_value(key)).as<Media::Brush>();
    }

    Style ThemeStyle(wchar_t const* key)
    {
        return Application::Current().Resources().Lookup(box_value(key)).as<Style>();
    }

    TextBlock Paragraph(hstring const& text)
    {
        TextBlock block;
        block.Text(text);
        block.Style(ThemeStyle(L"BodyTextBlockStyle"));
        block.Foreground(ThemeBrush(L"TextFillColorSecondaryBrush"));
        block.TextWrapping(TextWrapping::WrapWholeWords);
        block.Margin(ThicknessHelper::FromLengths(0, 8, 0, 4));
        return block;
    }

    std::string Trim(std::string text)
    {
        auto const first = text.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
        {
            return {};
        }
        return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    }

    core::CspRequirement CurrentRequirement()
    {
        return core::read_csp_requirement(PresetSession::Current().Working().server_cfg);
    }

    void ApplyRequirement(core::CspRequirement const& requirement)
    {
        auto& session = PresetSession::Current();
        session.Edit(&core::PresetConfig::server_cfg, core::write_csp_requirement(session.Working().server_cfg, requirement));
    }

    void ShowUrlError(TextBox const& box, bool invalid)
    {
        if (!invalid)
        {
            box.Description(nullptr);
            return;
        }
        TextBlock error;
        error.Text(Text(L"Csp_Links_InvalidUrl"));
        error.Foreground(ThemeBrush(L"SystemFillColorCriticalBrush"));
        error.Style(ThemeStyle(L"CaptionTextBlockStyle"));
        box.Description(error);
    }
}

namespace winrt::AcSrvApp::implementation
{
    CspPage::CspPage()
    {
        InitializeComponent();

        Cards::AddPageHeader(Header(), L"Nav_Csp", L"Csp_Subtitle");
        RulesTab().Header(box_value(Text(L"Csp_Tab_Rules")));
        RawTab().Header(box_value(Text(L"Csp_Tab_Raw")));
        LinksTab().Header(box_value(Text(L"Csp_Tab_Links")));
        RawDescription().Text(Text(L"Csp_Raw_Description"));
        Automation::AutomationProperties::SetName(RawEditor(), Text(L"Csp_Tab_Raw"));

        RawEditor().TextChanged([this](auto&&, auto&&) {
            if (m_loadingRaw)
            {
                return;
            }
            PresetSession::Current().Edit(&core::PresetConfig::csp_extra_options, ::AcSrvApp::FromUiText(RawEditor().Text()));
            m_rulesStale = true;
        });

        // Structured rules show what the raw editor wrote when their tab comes back.
        Tabs().SelectionChanged([this](auto&&, auto&&) {
            if (m_rulesStale && Tabs().SelectedItem() == RulesTab())
            {
                BuildRules();
            }
        });

        Loaded([this](auto&&, auto&&) {
            m_subscription = PresetSession::Current().Subscribe([this](PresetChange change) {
                if (::AcSrvApp::HasFlag(change, PresetChange::Content))
                {
                    BuildAll();
                }
            });
            BuildAll();
        });
        Unloaded([this](auto&&, auto&&) { PresetSession::Current().Unsubscribe(m_subscription); });
    }

    void CspPage::BuildAll()
    {
        BuildRules();
        LoadRaw();
        BuildLinks();
    }

    void CspPage::LoadRaw()
    {
        m_loadingRaw = true;
        RawEditor().Text(::AcSrvApp::ToUiText(PresetSession::Current().Working().csp_extra_options));
        m_loadingRaw = false;
    }

    void CspPage::ApplyOptions(std::string text)
    {
        PresetSession::Current().Edit(&core::PresetConfig::csp_extra_options, std::move(text));
        LoadRaw();
    }

    // ---- Rules tab ---------------------------------------------------------------------------

    void CspPage::BuildRules()
    {
        m_rulesStale = false;
        Cards::SetLoading(true);
        RulesBody().Children().Clear();

        BuildRequirement();

        auto const& options = PresetSession::Current().Working().csp_extra_options;
        for (auto const& [group, titleKey] : kRuleGroups)
        {
            auto const cards = Cards::AddGroup(RulesBody(), Text(titleKey));
            for (auto const& rule : core::csp_rules())
            {
                if (rule.group != group)
                {
                    continue;
                }
                auto const value = core::csp_rule_value(options, rule);
                auto const* target = &rule;
                auto const apply = [this, target](std::string const& next) {
                    auto const& current = PresetSession::Current().Working().csp_extra_options;
                    if (core::csp_rule_value(current, *target) == next)
                    {
                        return;
                    }
                    try
                    {
                        ApplyOptions(core::set_csp_rule(current, *target, next));
                    }
                    catch (std::invalid_argument const&)
                    {
                        // Editors only offer valid values.
                    }
                };

                UIElement editor{nullptr};
                switch (rule.kind)
                {
                case core::CspRuleKind::Toggle:
                    editor = Cards::MakeToggle(value == "1", [apply](bool on) { apply(on ? "1" : "0"); });
                    break;
                case core::CspRuleKind::Choice:
                {
                    std::vector<hstring> labels;
                    int selected = 0;
                    for (std::size_t i = 0; i < rule.choices.size(); ++i)
                    {
                        labels.push_back(::AcSrvApp::Strings::Get(rule.choices[i].label_resource_key));
                        if (rule.choices[i].value == value)
                        {
                            selected = static_cast<int>(i);
                        }
                    }
                    editor = Cards::MakeChoice(labels, selected, [apply, target](int index) {
                        apply(std::string{target->choices[static_cast<std::size_t>(index)].value});
                    });
                    break;
                }
                case core::CspRuleKind::Integer:
                default:
                    editor = Cards::MakeNumber(std::stoi(value), static_cast<int>(rule.min), static_cast<int>(rule.max),
                                               [apply](int number) { apply(std::to_string(number)); });
                    break;
                }
                Cards::AddTextCard(cards, ::AcSrvApp::Strings::Get(rule.label_resource_key),
                                   ::AcSrvApp::Strings::Get(rule.description_resource_key), editor);
            }
        }
        Cards::SetLoading(false);
    }

    void CspPage::BuildRequirement()
    {
        auto const requirement = CurrentRequirement();
        auto const cards = Cards::AddGroup(RulesBody(), Text(L"Csp_Group_Requirement"));

        m_minVersion = Cards::MakeNumber(requirement.min_version != 0 ? static_cast<int>(requirement.min_version) : kSuggestedMinVersion, 1,
                                         kMaxMinVersion, [this](int version) {
                                             auto next = CurrentRequirement();
                                             if (!next.required())
                                             {
                                                 return;
                                             }
                                             next.min_version = static_cast<std::uint32_t>(version);
                                             ApplyRequirement(next);
                                             UpdateRequirement();
                                         });
        Automation::AutomationProperties::SetName(m_minVersion, Text(L"Csp_MinVersion"));

        m_require = Cards::MakeToggle(requirement.required(), [this](bool on) {
            core::CspRequirement next{};
            if (on)
            {
                auto const version = m_minVersion.Value();
                next.min_version = std::isnan(version) ? kSuggestedMinVersion : static_cast<std::uint32_t>(version);
            }
            ApplyRequirement(next);
            UpdateRequirement();
        });

        StackPanel versionEditor;
        versionEditor.Orientation(Orientation::Horizontal);
        versionEditor.Spacing(12);
        versionEditor.Children().Append(m_minVersion);
        versionEditor.Children().Append(m_require);
        Cards::AddCard(cards, L"Csp_RequireVersion", L"Csp_RequireVersion_Description", versionEditor);
        Automation::AutomationProperties::SetName(m_require, Text(L"Csp_RequireVersion"));

        auto const option = [this](void (core::CspRequirement::*set)(bool) noexcept) {
            return [this, set](bool on) {
                auto next = CurrentRequirement();
                (next.*set)(on);
                if (next.min_version == 0)
                {
                    auto const version = m_minVersion.Value();
                    next.min_version = std::isnan(version) ? kSuggestedMinVersion : static_cast<std::uint32_t>(version);
                }
                ApplyRequirement(next);
                UpdateRequirement();
            };
        };
        m_carPhysics = Cards::MakeToggle(requirement.custom_car_physics(), option(&core::CspRequirement::set_custom_car_physics));
        Cards::AddCard(cards, L"Csp_CarPhysics", L"Csp_CarPhysics_Description", m_carPhysics);
        m_trackPhysics = Cards::MakeToggle(requirement.custom_track_physics(), option(&core::CspRequirement::set_custom_track_physics));
        Cards::AddCard(cards, L"Csp_TrackPhysics", L"Csp_TrackPhysics_Description", m_trackPhysics);
        m_hidePitCrew = Cards::MakeToggle(requirement.hide_pit_crew(), option(&core::CspRequirement::set_hide_pit_crew));
        Cards::AddCard(cards, L"Csp_HidePitCrew", L"Csp_HidePitCrew_Description", m_hidePitCrew);

        m_trackValue = TextBlock{};
        m_trackValue.Style(ThemeStyle(L"CaptionTextBlockStyle"));
        m_trackValue.Foreground(ThemeBrush(L"TextFillColorSecondaryBrush"));
        m_trackValue.IsTextSelectionEnabled(true);
        m_trackValue.TextWrapping(TextWrapping::Wrap);
        m_trackValue.Margin(ThicknessHelper::FromLengths(4, 4, 0, 0));
        cards.Children().Append(m_trackValue);

        UpdateRequirement();
    }

    void CspPage::UpdateRequirement()
    {
        auto const& serverCfg = PresetSession::Current().Working().server_cfg;
        auto const requirement = core::read_csp_requirement(serverCfg);
        auto const selection = core::read_content_selection(serverCfg);

        Cards::SetLoading(true);
        m_require.IsOn(requirement.required());
        m_carPhysics.IsOn(requirement.custom_car_physics());
        m_trackPhysics.IsOn(requirement.custom_track_physics());
        m_hidePitCrew.IsOn(requirement.hide_pit_crew());
        if (requirement.min_version != 0)
        {
            Cards::SetNumber(m_minVersion, static_cast<int>(requirement.min_version));
        }
        Cards::SetLoading(false);

        m_minVersion.IsEnabled(requirement.required());
        m_trackValue.Text(::AcSrvApp::Strings::Format(
            L"Csp_TrackValue", ::AcSrvApp::ToUiText(core::CspTrack{selection.track, requirement}.render())));
    }

    // ---- Mod Download Links tab --------------------------------------------------------------

    void CspPage::BuildLinks()
    {
        Cards::SetLoading(true);
        LinksBody().Children().Clear();
        m_updateExport = nullptr;
        LinksBody().Children().Append(Paragraph(Text(L"Csp_Links_Description")));

        auto const& working = PresetSession::Current().Working();
        try
        {
            (void)core::write_mod_download_links(working.cm_content, {});
        }
        catch (std::invalid_argument const&)
        {
            InfoBar bar;
            bar.Severity(InfoBarSeverity::Error);
            bar.Title(Text(L"Csp_Links_Unreadable_Title"));
            bar.Message(Text(L"Csp_Links_Unreadable"));
            bar.IsClosable(false);
            bar.IsOpen(true);
            Button reset;
            reset.Content(box_value(Text(L"Csp_Links_Reset")));
            reset.Click([this](auto&&, auto&&) {
                PresetSession::Current().Edit(&core::PresetConfig::cm_content, {});
                BuildLinks();
            });
            bar.ActionButton(reset);
            LinksBody().Children().Append(bar);
            Cards::SetLoading(false);
            return;
        }

        auto const selection = core::read_content_selection(working.server_cfg);
        auto const links = core::read_mod_download_links(working.cm_content, selection);
        if (links.empty())
        {
            LinksBody().Children().Append(Paragraph(Text(L"Csp_Links_NoContent")));
            Cards::SetLoading(false);
            return;
        }

        std::map<std::string, std::string> trackNames;
        std::map<std::string, std::string> carNames;
        auto const& library = ::AcSrvApp::LibraryService::Current().Library();
        for (auto const& track : library.tracks())
        {
            trackNames[track.id] = track.name;
        }
        for (auto const& car : library.cars())
        {
            carNames[car.id] = car.name;
        }

        StackPanel trackCards{nullptr};
        StackPanel carCards{nullptr};
        for (auto const& link : links)
        {
            auto const isTrack = link.kind == core::ModContentKind::Track;
            auto& cards = isTrack ? trackCards : carCards;
            if (!cards)
            {
                cards = Cards::AddGroup(LinksBody(), Text(isTrack ? L"Csp_Links_Track" : L"Csp_Links_Cars"));
            }

            auto const& names = isTrack ? trackNames : carNames;
            auto const name = names.find(link.id);
            auto const title = ::AcSrvApp::ToUiText(name != names.end() && !name->second.empty() ? name->second : link.id);

            TextBox url;
            url.Text(::AcSrvApp::ToUiText(link.url));
            url.Width(380);
            url.PlaceholderText(Text(L"Csp_Links_UrlPlaceholder"));
            url.IsSpellCheckEnabled(false);
            Automation::AutomationProperties::SetName(url, ::AcSrvApp::Strings::Format(L"Csp_Links_UrlFor", title));
            ShowUrlError(url, !link.url.empty() && !core::is_valid_download_url(link.url));

            TextBox version;
            version.Text(::AcSrvApp::ToUiText(link.version));
            version.Width(110);
            version.PlaceholderText(Text(L"Csp_Links_VersionPlaceholder"));
            version.IsSpellCheckEnabled(false);
            Automation::AutomationProperties::SetName(version, ::AcSrvApp::Strings::Format(L"Csp_Links_VersionFor", title));

            auto const save = [this, kind = link.kind, id = link.id, url, version]() {
                if (Cards::IsLoading())
                {
                    return;
                }
                auto const urlText = Trim(::AcSrvApp::FromUiText(url.Text()));
                auto const invalid = !urlText.empty() && !core::is_valid_download_url(urlText);
                ShowUrlError(url, invalid);
                if (invalid)
                {
                    return; // keep the last valid link until the URL is fixed
                }
                auto& session = PresetSession::Current();
                std::vector<core::ModDownloadLink> const changed{{kind, id, urlText, Trim(::AcSrvApp::FromUiText(version.Text()))}};
                try
                {
                    session.Edit(&core::PresetConfig::cm_content, core::write_mod_download_links(session.Working().cm_content, changed));
                }
                catch (std::invalid_argument const&)
                {
                    return;
                }
                if (m_updateExport)
                {
                    m_updateExport();
                }
            };
            url.TextChanged([save](auto&&, auto&&) { save(); });
            version.TextChanged([save](auto&&, auto&&) { save(); });

            StackPanel editor;
            editor.Orientation(Orientation::Horizontal);
            editor.Spacing(8);
            editor.Children().Append(url);
            editor.Children().Append(version);
            Cards::AddTextCard(cards, title, ::AcSrvApp::ToUiText(link.id), editor);
        }

        // What Content Manager clients receive for this preset.
        auto const exportCards = Cards::AddGroup(LinksBody(), Text(L"Csp_Links_ExportHeader"));
        exportCards.Children().Append(Paragraph(Text(L"Csp_Links_ExportDescription")));
        TextBlock preview;
        preview.FontFamily(Resources().Lookup(box_value(L"CspRawFont")).as<Media::FontFamily>());
        preview.FontSize(13);
        preview.IsTextSelectionEnabled(true);
        Border previewCard;
        previewCard.Padding(ThicknessHelper::FromUniformLength(12));
        previewCard.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        previewCard.BorderThickness(ThicknessHelper::FromUniformLength(1));
        previewCard.Background(ThemeBrush(L"CardBackgroundFillColorDefaultBrush"));
        previewCard.BorderBrush(ThemeBrush(L"CardStrokeColorDefaultBrush"));
        previewCard.Child(preview);
        exportCards.Children().Append(previewCard);

        m_updateExport = [preview]() {
            auto const& current = PresetSession::Current().Working();
            auto const json = core::cm_content_for(current.cm_content, core::read_content_selection(current.server_cfg));
            preview.Text(json.empty() ? Text(L"Csp_Links_ExportEmpty") : ::AcSrvApp::ToUiText(json));
        };
        m_updateExport();
        Cards::SetLoading(false);
    }
}
